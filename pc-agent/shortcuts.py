"""Kısayollar: shortcuts.json'dan okunur, cihazdaki 8 butona atanır.

Her kısayol:
  label : butonda görünen kısa yazı (en fazla ~4 harf) veya "icon:<ad>"
  name  : basınca ortada görünen açıklama
  type  : "keys"  -> keys: "ctrl+shift+esc" gibi tuş kombinasyonu
          "run"   -> cmd: komut satırı (ör. "calc", "powershell -File C:\\x.ps1")
          "open"  -> target: dosya, klasör, URL veya uygulama (ör. "spotify:", "https://...")
"""
import json
import os
import subprocess
import ctypes
from pathlib import Path

CONFIG = Path(__file__).with_name("shortcuts.json")
CREATE_NO_WINDOW = 0x08000000

# LVGL'in yerleşik ikonları (FontAwesome kod noktaları)
ICONS = {
    "audio": 0xF001, "video": 0xF008, "list": 0xF00B, "ok": 0xF00C, "close": 0xF00D,
    "power": 0xF011, "settings": 0xF013, "home": 0xF015, "download": 0xF019, "drive": 0xF01C,
    "refresh": 0xF021, "mute": 0xF026, "volume": 0xF028, "image": 0xF03E, "edit": 0xF304,
    "prev": 0xF048, "play": 0xF04B, "pause": 0xF04C, "stop": 0xF04D, "next": 0xF051,
    "eject": 0xF052, "plus": 0xF067, "minus": 0xF068, "eye": 0xF06E, "eye_close": 0xF070,
    "warning": 0xF071, "shuffle": 0xF074, "loop": 0xF079, "folder": 0xF07B, "upload": 0xF093,
    "call": 0xF095, "cut": 0xF0C4, "copy": 0xF0C5, "save": 0xF0C7, "bars": 0xF0C9,
    "envelope": 0xF0E0, "charge": 0xF0E7, "paste": 0xF0EA, "bell": 0xF0F3, "keyboard": 0xF11C,
    "gps": 0xF124, "file": 0xF158, "wifi": 0xF1EB, "battery": 0xF240, "usb": 0xF287,
    "bluetooth": 0xF293, "trash": 0xF2ED, "backspace": 0xF55A, "sd_card": 0xF7C2,
}

DEFAULT = [
    {"label": "icon:image", "name": "Ekran görüntüsü", "type": "keys", "keys": "win+shift+s"},
    {"label": "÷", "name": "Hesap makinesi", "type": "run", "cmd": "calc"},
    {"label": "icon:list", "name": "Görev Yöneticisi", "type": "keys", "keys": "ctrl+shift+esc"},
    {"label": "icon:home", "name": "Masaüstü", "type": "keys", "keys": "win+d"},
    {"label": "icon:folder", "name": "Dosya Gezgini", "type": "keys", "keys": "win+e"},
    {"label": "icon:eye_close", "name": "Kilitle", "type": "run", "cmd": "rundll32.exe user32.dll,LockWorkStation"},
    {"label": "icon:call", "name": "Mikrofon (Teams)", "type": "keys", "keys": "ctrl+shift+m"},
    {"label": "icon:settings", "name": "Ayarlar", "type": "keys", "keys": "win+i"},
]

VK = {
    "ctrl": 0x11, "shift": 0x10, "alt": 0x12, "win": 0x5B, "esc": 0x1B, "enter": 0x0D,
    "tab": 0x09, "space": 0x20, "backspace": 0x08, "delete": 0x2E, "insert": 0x2D,
    "home": 0x24, "end": 0x23, "pageup": 0x21, "pagedown": 0x22, "left": 0x25, "up": 0x26,
    "right": 0x27, "down": 0x28, "printscreen": 0x2C,
}
EXTENDED = {0x5B, 0x2E, 0x2D, 0x24, 0x23, 0x21, 0x22, 0x25, 0x26, 0x27, 0x28, 0x2C}
_user32 = ctypes.windll.user32


def _vk(name: str) -> int:
    name = name.strip().lower()
    if name in VK:
        return VK[name]
    if len(name) == 1 and name.isalnum():
        return ord(name.upper())
    if name.startswith("f") and name[1:].isdigit():
        return 0x6F + int(name[1:])  # F1 = 0x70
    raise ValueError(f"Bilinmeyen tuş: {name}")


def send_keys(combo: str):
    keys = [_vk(k) for k in combo.split("+")]
    for k in keys:
        _user32.keybd_event(k, 0, 0x1 if k in EXTENDED else 0, 0)
    for k in reversed(keys):
        _user32.keybd_event(k, 0, (0x1 if k in EXTENDED else 0) | 0x2, 0)


def load():
    if not CONFIG.exists():
        CONFIG.write_text(json.dumps(DEFAULT, ensure_ascii=False, indent=2), encoding="utf-8")
    try:
        data = json.loads(CONFIG.read_text(encoding="utf-8"))
        return data[:8]
    except Exception as e:
        print(f"shortcuts.json okunamadı: {e}")
        return DEFAULT


def device_label(sc) -> str:
    label = str(sc.get("label", "?"))
    if label.startswith("icon:"):
        code = ICONS.get(label[5:].strip().lower())
        return chr(code) if code else "?"
    return label[:5]


def run(sc):
    kind = sc.get("type")
    try:
        if kind == "keys":
            send_keys(sc["keys"])
        elif kind == "run":
            subprocess.Popen(sc["cmd"], shell=True, creationflags=CREATE_NO_WINDOW)
        elif kind == "open":
            os.startfile(sc["target"])
    except Exception as e:
        print(f"Kısayol çalıştırılamadı ({sc.get('name')}): {e}")
