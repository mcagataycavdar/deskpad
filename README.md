<p align="center">
  <img src="docs/images/banner.png" alt="DeskPad" width="100%">
</p>

<p align="center">
  <b>An open-source, multi-page desk companion for the Waveshare ESP32-S3-Touch-LCD-1.28</b><br>
  Windows volume &amp; media control · per-app mixer · shortcuts · system stats ·
  real-time 3D dice · hourglass simulation · virtual pet · monster-eye screensaver
</p>

<p align="center">
  <img alt="ESP32-S3" src="https://img.shields.io/badge/ESP32--S3-Arduino-E7352C?logo=espressif&logoColor=white">
  <img alt="LVGL" src="https://img.shields.io/badge/LVGL-8.3-2EC4B6">
  <img alt="PlatformIO" src="https://img.shields.io/badge/PlatformIO-build-F5822A?logo=platformio&logoColor=white">
  <img alt="Python" src="https://img.shields.io/badge/Python-3.10+-3776AB?logo=python&logoColor=white">
  <img alt="Windows" src="https://img.shields.io/badge/Windows-10%2F11-0078D6?logo=windows&logoColor=white">
  <img alt="License" src="https://img.shields.io/badge/license-MIT-green">
</p>

<p align="center">
  <a href="#-features">Features</a> ·
  <a href="#-hardware">Hardware</a> ·
  <a href="#-getting-started">Getting started</a> ·
  <a href="#-architecture">Architecture</a> ·
  <a href="#-protocol">Protocol</a> ·
  <a href="#-adding-a-page">Development</a>
</p>

---

## ✨ Features

DeskPad turns a 1.28" round touch display into a small desk device with **eight pages**. A quick horizontal swipe anywhere on the screen moves to the next page, and the pages loop around.

<table>
<tr>
<td width="33%" align="center"><img src="docs/images/dice.gif" width="240"><br><b>3D Dice</b></td>
<td width="33%" align="center"><img src="docs/images/sand.gif" width="240"><br><b>Hourglass / Water</b></td>
<td width="33%" align="center"><img src="docs/images/eye.gif" width="240"><br><b>Monster Eye</b></td>
</tr>
</table>

> These animations were rendered on a PC by running the same C++ rendering code that runs in the firmware.

| Page | What it does |
|---|---|
| 🎵 **Media** | Turn the ring around the edge to set the Windows master volume. Tap the centre to mute. ◀◀ ▶ ▶▶ buttons. Shows the current track and artist (Unicode text is supported). |
| 🫧 **Pıtır** | A jelly creature that lives on your desk. Its hunger, happiness and energy are stored in the board's flash, and time that passes while the board is off still counts. It shows hearts when you pet it, gets dizzy when you shake it, dances to music and falls asleep when you leave your PC. It grows up over the days. |
| 🎚️ **Mixer** | A separate slider for every app that is playing audio. One tap switches between speakers and headphones. |
| ⌨️ **Shortcuts** | Eight buttons arranged in a ring. Each one sends a key combo, runs a command or opens a file or URL. Configured in `shortcuts.json`. |
| 📊 **System** | CPU, RAM and NVIDIA GPU usage, plus GPU temperature. |
| 🎲 **Dice** | A **real cube (D6) and icosahedron (D20)** drawn by a software 3D renderer, with lighting, anti-aliasing, tumbling, bouncing and a shadow. Shake the device from any page to roll. A natural 20 or 1 on the D20 gets a special effect. |
| ⏳ **Sand** | A cellular sand simulation of about 2,000 grains, running on the second CPU core. In hourglass mode (1, 3 or 5 minutes), turning the device over reverses the flow. In free sand and water modes, the grains flow whichever way you tilt it. |
| ⚙️ **Settings** | Wi-Fi status, IP address, signal strength, PC link type (USB or Wi-Fi), battery level and brightness. |

**Screensaver:** after one minute without a touch, the screen opens a **monster eye** instead of dimming. It has a veined sclera, a fibrous iris and a reptilian slit pupil. It looks around, blinks and twitches now and then. Shake the device and it gets angry.

**Connectivity:** USB **or** Wi-Fi. On Wi-Fi the agent finds the device on the network by itself and authenticates it with **HMAC-SHA256** on every connection. Firmware can be updated **over the air (OTA)**, and the clock is set from the internet (NTP).

---

## 🔧 Hardware

| Part | Notes |
|---|---|
| [Waveshare ESP32-S3-Touch-LCD-1.28(-B)](https://www.waveshare.com/esp32-s3-touch-lcd-1.28-b.htm) | ESP32-S3R2 (2 MB PSRAM, 16 MB flash), GC9A01 240×240 round LCD, CST816S touch, QMI8658 IMU |
| USB-C cable | For the first flash and for Wi-Fi setup |
| 3.7 V Li-Po battery (optional) | For cordless use. The board has a charger on it. |

<details>
<summary>Pin mapping</summary>

| Function | GPIO |
|---|---|
| LCD SCLK / MOSI / CS / DC / RST / BL | 10 / 11 / 9 / 8 / 14 / 2 |
| I²C SDA / SCL (touch + IMU) | 6 / 7 |
| Touch RST | 13 |
| Battery ADC (÷3) | 1 |

</details>

---

## 🚀 Getting started

### 1. Firmware

1. Install [VS Code](https://code.visualstudio.com/) and the **PlatformIO IDE** extension.
2. Open the `firmware/` folder in VS Code.
3. Copy `firmware/ota_secret.example.ini` to **`ota_secret.ini`** and set your own OTA password. This file is git-ignored.
4. Connect the board over USB, then press **✓ Build** and **→ Upload** in the bottom bar. The LVGL and TFT_eSPI libraries are downloaded automatically.

> If no serial port shows up, install the WCH **CH343** driver, or reset the board while holding **BOOT**.

### 2. Windows agent

```powershell
cd pc-agent
pip install -r requirements.txt
```

- For everyday use, **double-click `DeskPad.pyw`**. An icon appears in the system tray: green means USB, blue means Wi-Fi, red means not connected and orange means paused.
- The tray menu has **Start with Windows**, **Pause** (frees the serial port so you can flash over USB), **Edit shortcuts** and **Open log**.
- For debugging, run the console version: `python deskpad_agent.py`

### 3. Wireless use (optional)

1. With the board plugged in over USB, choose **Set up Wi-Fi** from the tray menu and enter the network name and password. The ESP32 only connects to **2.4 GHz** networks.
2. The board joins the network and gives the agent an authentication key, which is saved in `pc-agent/config.json` (git-ignored).
3. Unplug the USB cable. The agent finds the board on the network by itself.
4. **OTA updates:** in the VS Code bottom bar, switch the environment to `env:deskpad_ota` and press **Upload**. The first time, you need a Windows Firewall rule (run in an admin PowerShell):
   ```powershell
   New-NetFirewallRule -DisplayName "DeskPad OTA" -Direction Inbound -Protocol TCP -LocalPort 43590 -Action Allow -Profile Private
   ```

### 4. Configuring shortcuts

Choose **Edit shortcuts** in the tray menu to open `shortcuts.json`. Save it, then choose **Reload shortcuts**.

```json
[
  {"label": "icon:image", "name": "Screenshot",    "type": "keys", "keys": "win+shift+s"},
  {"label": "Spt",        "name": "Spotify",       "type": "open", "target": "spotify:"},
  {"label": "PS",         "name": "Backup script", "type": "run",  "cmd": "powershell -File C:\\scripts\\backup.ps1"}
]
```

- `label` is what the button shows: up to 4–5 characters, or `icon:<name>`. The icon names (home, folder, settings, image…) are listed in `ICONS` in `pc-agent/shortcuts.py`.
- `type` is `keys` (a key combo), `run` (a command) or `open` (a file, folder, URL or app).

---

## 🧭 Architecture

```mermaid
flowchart LR
    subgraph ESP32["ESP32-S3 (firmware)"]
        direction TB
        UI["LVGL 8.3<br/>8 pages + swipe detector"]
        R3D["dice3d<br/>software 3D"]
        SAND["sand_sim<br/>core 0 / 60 Hz"]
        EYE["eye_render<br/>per-pixel shading"]
        NVS[("NVS<br/>pet, Wi-Fi, brightness")]
        LINK["pclink<br/>USB + TCP"]
        NET["net<br/>Wi-Fi · OTA · NTP · UDP beacon"]
        HW["GC9A01 (DMA, 80 MHz)<br/>CST816S · QMI8658"]
        UI --- R3D & SAND & EYE
        UI --- NVS
        UI --- LINK --- NET
        UI --- HW
    end

    subgraph PC["Windows (pc-agent)"]
        direction TB
        TRAY["DeskPad.pyw<br/>tray app"]
        SVC["service.py<br/>discovery · HMAC auth · protocol"]
        AUD["audio.py<br/>pycaw · IPolicyConfig"]
        MED["media.py<br/>WinRT SMTC"]
        SC["shortcuts.py"]
        SYS["sysinfo.py<br/>psutil · nvidia-smi"]
        TRAY --- SVC --- AUD & MED & SC & SYS
    end

    LINK <-- "USB serial (CH343P, 115200)<br/>or Wi-Fi TCP 3333" --> SVC
    NET -. "UDP 3334 beacon" .-> SVC
```

**Technical highlights**

- **Display pipeline:** LVGL double buffering with TFT_eSPI **DMA** over 80 MHz SPI, so LVGL renders into one buffer while the other is being sent to the screen.
- **3D dice:** convex polygon scan conversion with horizontal edge anti-aliasing and Xiaolin Wu lines, flat shading and a Blinn-Phong highlight. The final rotation is computed first so that the rolled face ends up facing the camera, and the tumble eases into it. The frame buffer lives in PSRAM.
- **Sand:** a cellular automaton in which the gravity angle is spread probabilistically across 8 directions. In the hourglass, flow through the neck is limited by "tokens", which makes the duration an accurate timer. A cell that empties cannot refill in the same step, so a realistic funnel forms in the upper bulb.
- **Swipe:** LVGL's own scrolling is turned off. A fast horizontal movement is detected in the touch-read layer and the touch is then cancelled with `lv_indev_reset`. The page changes even when the swipe starts on a button, a die or a list, and nothing gets clicked.
- **Security:** Wi-Fi credentials are accepted **over USB only**. Over TCP, the agent asks the device for an HMAC-SHA256 of a random nonce, so a fake "DeskPad" on the network can't trigger shortcuts on your PC. The OTA password is kept in a local `ota_secret.ini`, not in the repo.

<details>
<summary>📁 Project layout</summary>

```
DeskPad/
├── firmware/                  ESP32 (PlatformIO)
│   ├── platformio.ini         USB and OTA environments
│   ├── ota_secret.example.ini → copy to ota_secret.ini
│   ├── include/lv_conf.h
│   └── src/
│       ├── main.cpp           display, touch, swipe, main loop
│       ├── net.*              Wi-Fi, OTA, NTP, TCP, UDP beacon, HMAC
│       ├── pclink.*           line protocol (USB + Wi-Fi)
│       ├── imu.* clock.*      sensor, clock
│       ├── dice3d.*           3D dice renderer
│       ├── sand_sim.*         sand/water simulation
│       ├── eye*.*             screensaver
│       ├── fonts/             Montserrat with Turkish glyphs (lv_font_conv)
│       └── apps/              media, pet, mixer, shortcuts, system, dice, sand, settings
└── pc-agent/                  Windows (Python)
    ├── DeskPad.pyw            tray app
    ├── service.py             connection and protocol
    ├── audio.py media.py shortcuts.py sysinfo.py
    └── requirements.txt
```
</details>

> Code comments, the on-device UI and the tray menu are currently in Turkish. Contributions that add other languages are welcome.

---

## 📡 Protocol

Line-based UTF-8 in the form `KEY:VALUE\n`. It is the same over USB and Wi-Fi.

| Direction | Line | Meaning |
|---|---|---|
| Device → PC | `HELLO:DESKPAD-0.2` | Device started |
| Device → PC | `VOL:42` · `MUTE:TOGGLE` · `MEDIA:PLAYPAUSE/NEXT/PREV` | Media |
| Device → PC | `MIXSET:pid\|vol` · `OUT:NEXT` | Mixer |
| Device → PC | `SCRUN:3` | Run shortcut #3 |
| Device → PC | `AUTHR:<hex>` | HMAC response (Wi-Fi) |
| PC → Device | `WHO:` · `PING:` · `AUTH:<nonce>` | Identify / keep-alive / authenticate |
| PC → Device | `VOL:42` · `MUTE:0/1` · `PLAY:0/1` · `TRACK:Title\|Artist` | Media state |
| PC → Device | `MIX:BEGIN` · `MIXI:pid\|vol\|muted\|name` · `MIX:END` · `OUT:device` | Mixer |
| PC → Device | `SC:CLEAR` · `SC:i\|label\|name` | Shortcuts |
| PC → Device | `SYS:cpu\|ram\|gpu\|gpuC` · `TIME:unix\|utcOffset` · `IDLE:sec` | System, clock, user idle time |
| PC → Device | `WIFI:ssid\|password` → `WIFIOK:<key>` | Wi-Fi setup (**USB only**) |

---

## 🧩 Adding a page

```cpp
// firmware/src/apps/my_app.cpp
#include "../app.h"

namespace {
void create(lv_obj_t* page) {
  ui::makeTitle(page, "My page");
  // ... LVGL objects
}
}  // namespace

extern const App MY_APP = {"Mine", create, /*onMessage*/ nullptr, /*onLoop*/ nullptr};
```

Then add `&MY_APP` to the `APPS[]` list in `main.cpp`. To talk to the PC, call `pclink::send("KEY", value)` on the device and handle the key in `Session.handle` in `service.py`.

---

## 🛠️ Troubleshooting

| Symptom | Fix |
|---|---|
| Garbled or noisy display | In `platformio.ini`, set `SPI_FREQUENCY=40000000` |
| Sand or eyes move the wrong way | In `src/imu.cpp`, adjust `AXIS_SWAP`, `SIGN_X`, `SIGN_Y` |
| Touch is mirrored | In `src/main.cpp`, toggle `FLIP_180` |
| OTA hangs at "Waiting for device…" | Add the firewall rule (43590/TCP) and make sure the network profile is set to **Private** |
| Agent won't connect over Wi-Fi | Check that the network is 2.4 GHz, the profile is Private and `config.json` exists |
| No now-playing info | `pip install winrt-Windows.Media.Control winrt-Windows.Foundation winrt-runtime` |

---

## 🗺️ Roadmap

- [ ] Audio visualizer ring (WASAPI loopback + FFT)
- [ ] Artificial horizon and compass (IMU)
- [ ] Circular Pong
- [ ] Home lab cockpit (Proxmox, Docker, Zabbix)
- [ ] Pomodoro and notification center

Issues and pull requests are welcome.

---

## 📜 License &amp; credits

Released under the **[MIT](LICENSE)** license. © 2026 Mehmed Çağatay Çavdar

Third-party components:
- [LVGL](https://github.com/lvgl/lvgl): MIT
- [TFT_eSPI](https://github.com/Bodmer/TFT_eSPI): FreeBSD / MIT mix
- [Montserrat](https://github.com/JulietaUla/Montserrat) font (`firmware/src/fonts/`, converted with lv_font_conv): SIL Open Font License 1.1
- [pycaw](https://github.com/AndreMiras/pycaw), [pystray](https://github.com/moses-palmer/pystray), [pyserial](https://github.com/pyserial/pyserial), [psutil](https://github.com/giampaolo/psutil)
