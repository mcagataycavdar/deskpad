"""Windows ses kontrolü: ana ses, uygulama bazında ses, çıkış cihazı değiştirme."""
import time
from ctypes import HRESULT, POINTER, c_int, c_longlong, c_void_p, c_wchar_p, cast

import comtypes
from comtypes import CLSCTX_ALL, COMMETHOD, GUID, IUnknown
from pycaw.pycaw import AudioUtilities, IAudioEndpointVolume

E_RENDER = 0
DEVICE_STATE_ACTIVE = 1
ROLE_MULTIMEDIA = 1


# ---------------------------------------------------------------- ana ses
class MasterVolume:
    """Varsayılan çıkış cihazının sesi. Cihaz değişebileceği için 3 sn'de bir yeniden bağlanır."""

    def __init__(self):
        self._ep = None
        self._acquired = 0.0

    def invalidate(self):
        self._ep = None

    def _endpoint(self):
        if self._ep is None or time.monotonic() - self._acquired > 3:
            dev = AudioUtilities.GetSpeakers()
            ep = getattr(dev, "EndpointVolume", None)  # yeni pycaw sürümleri
            if ep is None:                              # eski pycaw sürümleri
                iface = dev.Activate(IAudioEndpointVolume._iid_, CLSCTX_ALL, None)
                ep = cast(iface, POINTER(IAudioEndpointVolume))
            self._ep, self._acquired = ep, time.monotonic()
        return self._ep

    def get(self):
        try:
            ep = self._endpoint()
            return round(ep.GetMasterVolumeLevelScalar() * 100), bool(ep.GetMute())
        except Exception:
            self._ep = None
            return None

    def set(self, pct: int):
        try:
            self._endpoint().SetMasterVolumeLevelScalar(max(0, min(100, pct)) / 100, None)
        except Exception:
            self._ep = None

    def toggle_mute(self):
        try:
            ep = self._endpoint()
            ep.SetMute(0 if ep.GetMute() else 1, None)
        except Exception:
            self._ep = None


# ---------------------------------------------------------------- uygulama bazında
def _session_name(s) -> str:
    try:
        name = s.Process.name()
    except Exception:
        return ""
    if name.lower().endswith(".exe"):
        name = name[:-4]
    return name[:1].upper() + name[1:]


def list_sessions(limit: int = 8):
    """[(pid, ad, ses%, sessiz)] - ses çalabilen uygulamalar."""
    out = []
    for s in AudioUtilities.GetAllSessions():
        if s.Process is None:
            continue
        name = _session_name(s)
        if not name:
            continue
        try:
            vol = s.SimpleAudioVolume
            out.append((s.ProcessId, name, round(vol.GetMasterVolume() * 100), bool(vol.GetMute())))
        except Exception:
            continue
    out.sort(key=lambda x: x[1].lower())
    return out[:limit]


def set_session_volume(pid: int, pct: int):
    for s in AudioUtilities.GetAllSessions():
        if s.Process is not None and s.ProcessId == pid:
            try:
                s.SimpleAudioVolume.SetMasterVolume(max(0, min(100, pct)) / 100, None)
            except Exception:
                pass


# ---------------------------------------------------------------- çıkış cihazı
class IPolicyConfig(IUnknown):
    # Belgelenmemiş ama Windows 7-11'de kararlı arayüz (AudioDeviceCmdlets vb. kullanır).
    # Metot sırası vtable'a göre önemli.
    _iid_ = GUID("{f8679f50-850a-41cf-9c72-430f290290c8}")
    _methods_ = [
        COMMETHOD([], HRESULT, "GetMixFormat", (["in"], c_wchar_p), (["in"], c_void_p)),
        COMMETHOD([], HRESULT, "GetDeviceFormat", (["in"], c_wchar_p), (["in"], c_int), (["in"], c_void_p)),
        COMMETHOD([], HRESULT, "ResetDeviceFormat", (["in"], c_wchar_p)),
        COMMETHOD([], HRESULT, "SetDeviceFormat", (["in"], c_wchar_p), (["in"], c_void_p), (["in"], c_void_p)),
        COMMETHOD([], HRESULT, "GetProcessingPeriod", (["in"], c_wchar_p), (["in"], c_int),
                  (["in"], POINTER(c_longlong)), (["in"], POINTER(c_longlong))),
        COMMETHOD([], HRESULT, "SetProcessingPeriod", (["in"], c_wchar_p), (["in"], POINTER(c_longlong))),
        COMMETHOD([], HRESULT, "GetShareMode", (["in"], c_wchar_p), (["in"], c_void_p)),
        COMMETHOD([], HRESULT, "SetShareMode", (["in"], c_wchar_p), (["in"], c_void_p)),
        COMMETHOD([], HRESULT, "GetPropertyValue", (["in"], c_wchar_p), (["in"], c_void_p), (["in"], c_void_p)),
        COMMETHOD([], HRESULT, "SetPropertyValue", (["in"], c_wchar_p), (["in"], c_void_p), (["in"], c_void_p)),
        COMMETHOD([], HRESULT, "SetDefaultEndpoint", (["in"], c_wchar_p), (["in"], c_int)),
        COMMETHOD([], HRESULT, "SetEndpointVisibility", (["in"], c_wchar_p), (["in"], c_int)),
    ]


CLSID_POLICY_CONFIG = GUID("{870af99c-171d-4f9e-af0d-e63df40c2bc9}")


def list_outputs():
    """([(id, ad)], varsayılan_id)"""
    enum = AudioUtilities.GetDeviceEnumerator()
    coll = enum.EnumAudioEndpoints(E_RENDER, DEVICE_STATE_ACTIVE)
    devices = []
    for i in range(coll.GetCount()):
        dev = AudioUtilities.CreateDevice(coll.Item(i))
        devices.append((dev.id, dev.FriendlyName or "Bilinmeyen cihaz"))
    default_id = enum.GetDefaultAudioEndpoint(E_RENDER, ROLE_MULTIMEDIA).GetId()
    return devices, default_id


def default_output_name() -> str:
    devices, default_id = list_outputs()
    for dev_id, name in devices:
        if dev_id == default_id:
            return name
    return "?"


def set_default_output(dev_id: str):
    policy = comtypes.CoCreateInstance(CLSID_POLICY_CONFIG, IPolicyConfig, CLSCTX_ALL)
    for role in (0, 1, 2):  # konsol, multimedya, iletişim
        policy.SetDefaultEndpoint(dev_id, role)


def cycle_output() -> str:
    """Sıradaki çıkış cihazına geçer, yeni cihazın adını döner."""
    devices, default_id = list_outputs()
    if not devices:
        return "?"
    ids = [d[0] for d in devices]
    idx = (ids.index(default_id) + 1) % len(ids) if default_id in ids else 0
    set_default_output(devices[idx][0])
    return devices[idx][1]
