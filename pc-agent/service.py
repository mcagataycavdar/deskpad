"""DeskPad bağlantı servisi: cihazı USB'de ya da Wi-Fi'de bulur, konuşur, kopunca yeniden bağlanır.
Hem konsoldan (deskpad_agent.py) hem tepsi uygulamasından (DeskPad.pyw) kullanılır.

Öncelik: USB takılıysa USB. Değilse Wi-Fi (cihaz UDP 3334'ten kendini duyurur, TCP 3333).
Wi-Fi'de ajan her bağlantıda cihazı HMAC-SHA256 ile doğrular (anahtar USB kurulumunda alınır)."""
import ctypes
import hashlib
import hmac
import json
import queue
import secrets
import socket
import threading
import time
from pathlib import Path

import comtypes
import serial
from serial.tools import list_ports

import audio
import media
import shortcuts
import sysinfo

BAUD = 115200
WCH_VID = 0x1A86  # CH343P USB-seri çipi
TCP_PORT = 3333
BEACON_PORT = 3334
CONFIG = Path(__file__).with_name("config.json")


# ---------------------------------------------------------------- ayarlar (doğrulama anahtarı, son IP)
def load_config() -> dict:
    try:
        return json.loads(CONFIG.read_text(encoding="utf-8"))
    except Exception:
        return {}


def save_config(cfg: dict):
    CONFIG.write_text(json.dumps(cfg, indent=2), encoding="utf-8")


# ---------------------------------------------------------------- Wi-Fi taşıma katmanı
class TcpTransport:
    """serial.Serial ile aynı read/write arayüzü."""

    def __init__(self, ip: str, port: int = TCP_PORT):
        self.sock = socket.create_connection((ip, port), timeout=3)
        self.sock.settimeout(0.05)
        self.sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)

    def read(self, n: int) -> bytes:
        try:
            data = self.sock.recv(n)
        except socket.timeout:
            return b""
        if not data:
            raise ConnectionError("cihaz bağlantıyı kapattı")
        return data

    def write(self, data: bytes):
        self.sock.sendall(data)

    def close(self):
        try:
            self.sock.close()
        except OSError:
            pass

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.close()


def discover(timeout: float = 3.0):
    """Cihazın UDP duyurusunu bekle -> IP ya da None."""
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    try:
        s.bind(("", BEACON_PORT))
        s.settimeout(timeout)
        data, addr = s.recvfrom(256)
        parts = data.decode("ascii", "ignore").split()
        if len(parts) >= 2 and parts[0] == "DESKPAD":
            return parts[1]
    except (socket.timeout, OSError):
        return None
    finally:
        s.close()
    return None


def read_line(t, timeout: float) -> str:
    buf = b""
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        buf += t.read(256)
        if b"\n" in buf:
            return buf.split(b"\n", 1)[0].decode("utf-8", "ignore").strip()
    return ""


def authenticate(t, token: str) -> bool:
    nonce = secrets.token_hex(16)
    t.write(f"AUTH:{nonce}\n".encode())
    expected = hmac.new(token.encode(), nonce.encode(), hashlib.sha256).hexdigest()
    end = time.monotonic() + 4
    while time.monotonic() < end:
        line = read_line(t, 1.0)
        if line.startswith("AUTHR:"):
            return hmac.compare_digest(line[6:], expected)
    return False


def current_wifi_ssid() -> str:
    """Bilgisayarın bağlı olduğu Wi-Fi adı (Wi-Fi kurulum penceresini doldurmak için)."""
    import subprocess
    try:
        out = subprocess.run(["netsh", "wlan", "show", "interfaces"], capture_output=True, text=True,
                             timeout=3, creationflags=0x08000000, encoding="utf-8", errors="ignore").stdout
        for line in out.splitlines():
            key, _, val = line.partition(":")
            if key.strip() == "SSID":
                return val.strip()
    except Exception:
        pass
    return ""


class _LASTINPUTINFO(ctypes.Structure):
    _fields_ = [("cbSize", ctypes.c_uint), ("dwTime", ctypes.c_uint)]


def idle_seconds() -> int:
    """Kullanıcının klavye/fareye en son dokunmasından bu yana geçen süre."""
    info = _LASTINPUTINFO()
    info.cbSize = ctypes.sizeof(info)
    if not ctypes.windll.user32.GetLastInputInfo(ctypes.byref(info)):
        return 0
    return max(0, (ctypes.windll.kernel32.GetTickCount() - info.dwTime) // 1000)


def utc_offset_seconds() -> int:
    t = time.localtime()
    return t.tm_gmtoff if t.tm_gmtoff is not None else -time.timezone


def clean(s: str, limit: int = 60) -> str:
    """Protokolü bozacak karakterleri temizle (UTF-8 serbest, cihazda Türkçe font var)."""
    s = (s or "").replace("|", "/").replace("\n", " ").replace("\r", " ")
    return s[:limit]


def find_port(explicit=None):
    if explicit:
        return explicit
    for p in list_ports.comports():
        if p.vid == WCH_VID:
            return p.device
    return None


def open_port(name: str) -> serial.Serial:
    s = serial.Serial()
    s.port = name
    s.baudrate = BAUD
    s.timeout = 0.05
    s.dtr = False  # DTR/RTS kapalı: yoksa otomatik indirme devresi kartı resetleyebilir
    s.rts = False
    s.open()
    return s


class Session:
    """Açık bir bağlantı (USB ya da Wi-Fi) üzerinde tek bir oturum."""

    def __init__(self, ser, log, usb=True, commands=None, on_token=None):
        self.ser = ser
        self.log = log
        self.usb = usb
        self.commands = commands      # tepsi menüsünden gelen istekler (ör. Wi-Fi kurulumu)
        self.on_token = on_token
        self.vol = audio.MasterVolume()
        self.shortcuts = shortcuts.load()
        self.reset_cache()

    def reset_cache(self):
        self.last_vol = None
        self.last_track = None
        self.last_mix = None
        self.last_out = None
        self.sent_shortcuts = False

    def send(self, key, value=""):
        self.ser.write(f"{key}:{value}\n".encode("utf-8"))

    # ---- cihazdan gelenler
    def handle(self, line: str):
        key, _, value = line.partition(":")
        if key == "HELLO":
            self.log(f"Cihaz: {value}")
            self.reset_cache()
            self.push_time()
        elif key == "INFO":
            self.log(f"Cihaz bilgisi: {value}")
        elif key == "WIFIOK" and self.usb:
            self.log("Wi-Fi bilgileri cihaza kaydedildi, doğrulama anahtarı alındı.")
            if self.on_token:
                self.on_token(value)
        elif key == "VOL" and value.isdigit():
            self.vol.set(int(value))
            self.last_vol = None
        elif key == "MUTE" and value == "TOGGLE":
            self.vol.toggle_mute()
        elif key == "MEDIA":
            media.press_media_key(value)
            self.last_track = None
        elif key == "MIXSET":
            pid, _, v = value.partition("|")
            if pid.isdigit() and v.isdigit():
                audio.set_session_volume(int(pid), int(v))
        elif key == "OUT" and value == "NEXT":
            try:
                name = audio.cycle_output()
                self.log(f"Çıkış cihazı: {name}")
            except Exception as e:
                self.log(f"Çıkış cihazı değiştirilemedi: {e}")
            self.vol.invalidate()
            self.last_out = None
            self.last_vol = None
        elif key == "SCRUN" and value.isdigit():
            i = int(value)
            if i < len(self.shortcuts):
                shortcuts.run(self.shortcuts[i])

    # ---- periyodik gönderimler
    def push_volume(self):
        state = self.vol.get()
        if state is not None and state != self.last_vol:
            self.send("VOL", state[0])
            self.send("MUTE", int(state[1]))
            self.last_vol = state

    def push_track(self):
        np = media.now_playing()
        if np is not None and np != self.last_track:
            title, artist, playing = np
            self.send("TRACK", f"{clean(title)}|{clean(artist)}")
            self.send("PLAY", int(playing))
            self.last_track = np

    def push_mixer(self):
        try:
            sessions = audio.list_sessions()
        except Exception:
            return
        if sessions == self.last_mix:
            return
        self.send("MIX", "BEGIN")
        for pid, name, v, m in sessions:
            self.send("MIXI", f"{pid}|{v}|{int(m)}|{clean(name, 30)}")
        self.send("MIX", "END")
        self.last_mix = sessions

    def push_output(self):
        try:
            name = audio.default_output_name()
        except Exception:
            return
        if name != self.last_out:
            self.send("OUT", clean(name, 40))
            self.last_out = name

    def push_shortcuts(self):
        self.send("SC", "CLEAR")
        for i, sc in enumerate(self.shortcuts):
            self.send("SC", f"{i}|{clean(shortcuts.device_label(sc), 8)}|{clean(sc.get('name', ''), 30)}")
        self.sent_shortcuts = True

    def push_time(self):
        self.send("TIME", f"{int(time.time())}|{utc_offset_seconds()}")

    def push_system(self):
        cpu, ram, gpu, temp = sysinfo.snapshot()
        self.send("SYS", f"{cpu}|{ram}|{gpu}|{temp}")

    def run(self, should_stop):
        self.send("WHO")
        buf = b""
        timers = {}

        def due(name, period):
            now = time.monotonic()
            if now - timers.get(name, 0) >= period:
                timers[name] = now
                return True
            return False

        while not should_stop():
            if self.commands is not None:
                try:
                    cmd, payload = self.commands.get_nowait()
                    if cmd == "WIFI":
                        if self.usb:
                            self.send("WIFI", payload)
                        else:
                            self.log("Wi-Fi kurulumu sadece USB bağlıyken yapılabilir.")
                except queue.Empty:
                    pass
            data = self.ser.read(256)
            if data:
                buf += data
                while b"\n" in buf:
                    raw, buf = buf.split(b"\n", 1)
                    line = raw.decode("utf-8", "ignore").strip()
                    if line:
                        self.handle(line)

            self.push_volume()
            if not self.sent_shortcuts:
                self.push_shortcuts()
            if due("track_refresh", 10.0):
                self.last_track = None  # değişmese de ara sıra tekrar gönder (cihaz kaçırdıysa toparlansın)
            if due("track", 1.0) or (self.last_track is None and due("track_fast", 0.3)):
                self.push_track()
            if due("mix", 1.5) or self.last_mix is None:
                self.push_mixer()
            if due("out", 3.0) or self.last_out is None:
                self.push_output()
            if due("sys", 1.0):
                self.push_system()
            if due("time", 60.0):
                self.push_time()
            if due("idle", 5.0):
                self.send("IDLE", idle_seconds())
            if due("ping", 1.0):
                self.send("PING")


class AgentService:
    """Arka planda çalışan, kopunca yeniden bağlanan servis."""

    def __init__(self, port=None, log=print):
        self.port = port
        self.log = log
        self.status = "Başlatılıyor"
        self.connected = False
        self._stop = threading.Event()
        self._paused = threading.Event()
        self._thread = None
        self.commands = queue.Queue()
        self.config = load_config()

    # duraklat = seri portu bırak (karta yükleme yapabilmek için)
    @property
    def paused(self):
        return self._paused.is_set()

    def set_paused(self, value: bool):
        if value:
            self._paused.set()
        else:
            self._paused.clear()

    def start(self):
        self._thread = threading.Thread(target=self.run_forever, daemon=True)
        self._thread.start()

    def stop(self):
        self._stop.set()

    def _set_status(self, text, connected=False):
        if text != self.status:
            self.log(text)
        self.status, self.connected = text, connected

    def request_wifi(self, ssid: str, password: str):
        self.commands.put(("WIFI", f"{ssid}|{password}"))

    def _save_token(self, token: str):
        self.config["token"] = token
        save_config(self.config)

    def _usb_session(self, port):
        with open_port(port) as ser:
            self._set_status(f"Bağlı (USB): {port}", True)
            Session(ser, self.log, usb=True, commands=self.commands, on_token=self._save_token).run(
                lambda: self._stop.is_set() or self._paused.is_set())

    def _wifi_session(self):
        token = self.config.get("token")
        if not token:
            return False  # Wi-Fi hiç kurulmadı
        ip = discover(2.5) or self.config.get("ip")
        if not ip:
            return False
        try:
            t = TcpTransport(ip)
        except OSError:
            return False
        with t:
            if not authenticate(t, token):
                self._set_status(f"{ip} doğrulanamadı (yanlış cihaz?)")
                time.sleep(3)
                return True
            if self.config.get("ip") != ip:
                self.config["ip"] = ip
                save_config(self.config)
            self._set_status(f"Bağlı (Wi-Fi): {ip}", True)
            # USB takılırsa Wi-Fi oturumunu bırak, USB'ye geç (port taraması 2 sn'de bir)
            check = {"t": 0.0, "usb": False}

            def should_stop():
                if time.monotonic() - check["t"] > 2:
                    check["t"] = time.monotonic()
                    check["usb"] = find_port(self.port) is not None
                return self._stop.is_set() or self._paused.is_set() or check["usb"]

            Session(t, self.log, usb=False, commands=self.commands).run(should_stop)
        return True

    def run_forever(self):
        comtypes.CoInitialize()  # bu thread'de COM (ses API'leri) kullanılacak
        while not self._stop.is_set():
            if self._paused.is_set():
                self._set_status("Duraklatıldı (port serbest)")
                time.sleep(0.5)
                continue
            try:
                port = find_port(self.port)
                if port:
                    self._usb_session(port)
                elif not self._wifi_session():
                    self._set_status("Cihaz bulunamadı (USB / Wi-Fi), bekleniyor")
                    time.sleep(2)
            except (serial.SerialException, OSError, ConnectionError) as e:
                self._set_status(f"Bağlantı koptu ({e.__class__.__name__}), tekrar deneniyor")
                time.sleep(2)
            except Exception as e:
                self._set_status(f"Hata: {e}")
                time.sleep(2)
        self._set_status("Durduruldu")
