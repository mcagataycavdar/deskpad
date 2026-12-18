"""Medya tuşları ve Windows'ta çalan parça bilgisi."""
import asyncio
import ctypes

try:
    from winrt.windows.media.control import (
        GlobalSystemMediaTransportControlsSessionManager as MediaManager,
    )
    HAVE_NOW_PLAYING = True
except ImportError:
    HAVE_NOW_PLAYING = False

_user32 = ctypes.windll.user32
MEDIA_KEYS = {"PLAYPAUSE": 0xB3, "NEXT": 0xB0, "PREV": 0xB1, "STOP": 0xB2}


def press_media_key(name: str):
    vk = MEDIA_KEYS.get(name)
    if vk is None:
        return
    _user32.keybd_event(vk, 0, 0x1, 0)        # KEYEVENTF_EXTENDEDKEY
    _user32.keybd_event(vk, 0, 0x1 | 0x2, 0)  # + KEYEVENTF_KEYUP


async def _now_playing_async():
    mgr = await MediaManager.request_async()
    session = mgr.get_current_session()
    if session is None:
        return "", "", False
    props = await session.try_get_media_properties_async()
    status = int(session.get_playback_info().playback_status)  # 4 = Playing
    return props.title or "", props.artist or "", status == 4


def now_playing():
    """(başlık, sanatçı, çalıyor_mu) veya None"""
    if not HAVE_NOW_PLAYING:
        return None
    try:
        return asyncio.run(_now_playing_async())
    except Exception:
        return None
