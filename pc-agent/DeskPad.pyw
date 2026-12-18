"""
DeskPad tepsi uygulaması: saatin yanında ikon, konsol penceresi yok.
Çift tıklayarak çalıştır (pythonw ile açılır).

Menü:
  - Duraklat: seri portu bırakır -> PlatformIO ile karta yükleme yapabilirsin
  - Windows ile başlat: oturum açınca otomatik çalışır
  - Kısayolları düzenle: shortcuts.json'u açar (kaydedince ajanı yeniden başlat / Duraklat-Devam)
"""
import logging
import os
import sys
import threading
import time
import winreg
from pathlib import Path

import pystray
from PIL import Image, ImageDraw

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
os.chdir(HERE)

from service import AgentService, current_wifi_ssid  # noqa: E402
import shortcuts  # noqa: E402

LOG_FILE = HERE / "deskpad.log"
logging.basicConfig(filename=LOG_FILE, level=logging.INFO, encoding="utf-8",
                    format="%(asctime)s %(message)s")

RUN_KEY = r"Software\Microsoft\Windows\CurrentVersion\Run"
APP_NAME = "DeskPad"


# ---------------------------------------------------------------- otomatik başlatma
def _startup_command() -> str:
    exe = Path(sys.executable)
    pythonw = exe.with_name("pythonw.exe") if exe.name.lower() == "python.exe" else exe
    return f'"{pythonw}" "{Path(__file__).resolve()}"'


def autostart_enabled() -> bool:
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, RUN_KEY) as k:
            winreg.QueryValueEx(k, APP_NAME)
            return True
    except OSError:
        return False


def set_autostart(enabled: bool):
    with winreg.OpenKey(winreg.HKEY_CURRENT_USER, RUN_KEY, 0, winreg.KEY_SET_VALUE) as k:
        if enabled:
            winreg.SetValueEx(k, APP_NAME, 0, winreg.REG_SZ, _startup_command())
        else:
            try:
                winreg.DeleteValue(k, APP_NAME)
            except OSError:
                pass


# ---------------------------------------------------------------- ikon
def make_icon(color: str) -> Image.Image:
    img = Image.new("RGBA", (64, 64), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.ellipse((4, 4, 60, 60), fill=(17, 24, 39, 255))
    d.arc((10, 10, 54, 54), start=135, end=45, fill=color, width=7)
    d.ellipse((26, 26, 38, 38), fill=color)
    return img


ICONS = {
    "connected": make_icon("#2EC4B6"),
    "wifi": make_icon("#3A9BDC"),
    "waiting": make_icon("#E63946"),
    "paused": make_icon("#F4A261"),
}


def main():
    svc = AgentService(log=logging.info)

    def status_text(_item):
        return f"Durum: {svc.status}"

    def toggle_pause(_icon, _item):
        svc.set_paused(not svc.paused)

    def toggle_autostart(_icon, _item):
        set_autostart(not autostart_enabled())

    def edit_shortcuts(_icon, _item):
        shortcuts.load()  # yoksa varsayılanı oluşturur
        os.startfile(shortcuts.CONFIG)

    def reload_shortcuts(_icon, _item):
        # bağlantıyı kısa süre kesip yeniden kurunca kısayollar baştan okunur
        svc.set_paused(True)
        time.sleep(0.8)
        svc.set_paused(False)

    def setup_wifi(_icon, _item):
        # Wi-Fi bilgisi sadece USB kablosu takılıyken cihaza gönderilir
        def dialog():
            import tkinter as tk
            from tkinter import messagebox, simpledialog
            root = tk.Tk()
            root.withdraw()
            root.attributes("-topmost", True)
            if "USB" not in svc.status:
                messagebox.showwarning("DeskPad", "Wi-Fi kurulumu için cihaz USB kablosuyla bağlı olmalı.", parent=root)
                root.destroy()
                return
            ssid = simpledialog.askstring("DeskPad Wi-Fi", "Wi-Fi ağ adı (SSID):",
                                          initialvalue=current_wifi_ssid(), parent=root)
            if ssid:
                pw = simpledialog.askstring("DeskPad Wi-Fi", f"'{ssid}' şifresi:", show="•", parent=root)
                if pw is not None:
                    svc.request_wifi(ssid, pw)
                    messagebox.showinfo("DeskPad", "Gönderildi. Cihaz bağlanınca Ayarlar sayfasında IP görünecek.\n"
                                        "Artık USB kablosunu çıkarabilirsin.", parent=root)
            root.destroy()
        threading.Thread(target=dialog, daemon=True).start()

    def quit_app(icon, _item):
        svc.stop()
        icon.stop()

    menu = pystray.Menu(
        pystray.MenuItem(status_text, None, enabled=False),
        pystray.Menu.SEPARATOR,
        pystray.MenuItem("Duraklat (karta yükleme için)", toggle_pause, checked=lambda _: svc.paused),
        pystray.MenuItem("Windows ile başlat", toggle_autostart, checked=lambda _: autostart_enabled()),
        pystray.MenuItem("Wi-Fi'yi ayarla (USB bağlıyken)", setup_wifi),
        pystray.MenuItem("Kısayolları düzenle", edit_shortcuts),
        pystray.MenuItem("Kısayolları yeniden yükle", reload_shortcuts),
        pystray.MenuItem("Günlüğü aç", lambda *_: os.startfile(LOG_FILE)),
        pystray.Menu.SEPARATOR,
        pystray.MenuItem("Çıkış", quit_app),
    )
    icon = pystray.Icon(APP_NAME, ICONS["waiting"], "DeskPad", menu)

    def watcher():
        last = None
        while not svc._stop.is_set():
            state = "paused" if svc.paused else (
                ("wifi" if "Wi-Fi" in svc.status else "connected") if svc.connected else "waiting")
            if state != last:
                icon.icon = ICONS[state]
                icon.title = f"DeskPad - {svc.status}"
                last = state
            icon.update_menu()
            time.sleep(1)

    svc.start()
    threading.Thread(target=watcher, daemon=True).start()
    icon.run()


if __name__ == "__main__":
    main()
