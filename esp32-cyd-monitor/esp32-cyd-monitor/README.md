# ESP32 CYD System Monitor

Turns a "Cheap Yellow Display" (ESP32-2432S028R or similar) into a little
USB-powered dashboard showing CPU, RAM, GPU usage, the time, and weather.

**How it works:** the ESP32 does *not* connect to WiFi. Your computer
already has internet and already knows its own CPU/RAM/GPU stats, so a
small Python script on the computer collects that data (and the weather)
and streams it to the board over the same USB cable that powers it. The
firmware just parses the incoming JSON and draws it.

```
[ Your PC ] --USB serial--> [ ESP32 CYD ] --draws--> [ screen ]
  psutil/GPU/weather            TFT_eSPI
```

---

## 1. Flashing the firmware

### Install tools
1. Install [VS Code](https://code.visualstudio.com/).
2. Install the **PlatformIO IDE** extension from the VS Code marketplace.
3. Install the USB driver for your board's USB-to-serial chip if Windows
   doesn't detect it automatically — most CYD boards use **CP2102**
   ([driver here](https://www.silabs.com/developers/usb-to-uart-bridge-vcp-drivers)),
   some use CH340.

### Build & upload
1. Open the `esp32-cyd-monitor` folder in VS Code (PlatformIO will detect
   `platformio.ini` automatically).
2. Plug the CYD into your computer via USB.
3. In the PlatformIO sidebar, click **Upload** (or run `pio run -t upload`
   in the terminal). PlatformIO will download the libraries
   (`TFT_eSPI`, `ArduinoJson`) automatically on first build.
4. If it can't find the port, set it explicitly by adding this line under
   `[env:esp32dev]` in `platformio.ini`:
   ```ini
   upload_port = COM5   ; or /dev/ttyUSB0, /dev/cu.usbserial-XXXX, etc.
   ```

### If the screen shows garbled colors or stays blank
CYD boards ship with slightly different display controllers across
batches. In `platformio.ini`, try changing:
```ini
-DILI9341_DRIVER=1
```
to
```ini
-DILI9341_2_DRIVER=1
```
and re-upload. If your board is a 2.8" ST7789-based variant instead,
swap in `-DST7789_DRIVER=1` and adjust `TFT_WIDTH`/`TFT_HEIGHT` (usually
still 240x320) — check the listing you bought it from for the exact chip.

---

## 1b. (Optional) Flash it from a website instead

`web-flasher/` is a self-contained page that flashes the board straight
from Chrome or Edge using the [Web Serial API](https://developer.chrome.com/docs/capabilities/serial) —
no VS Code, no drivers menu, just a "Connect" button. This is handy once
you've built the firmware once and want to reflash it later, or want to
let someone else flash their board without installing anything.

**One-time setup — compile the binaries PlatformIO needs:**
```bash
cd esp32-cyd-monitor
pio run
```
This produces the files the web flasher needs at
`.pio/build/esp32dev/bootloader.bin`, `partitions.bin`, and `firmware.bin`.
Copy those three into `web-flasher/bin/`.

You also need `boot_app0.bin`, which comes from the Arduino ESP32 core
PlatformIO already downloaded — find it under:
```
~/.platformio/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin
```
(on Windows: `%USERPROFILE%\.platformio\packages\...`) and copy it into
`web-flasher/bin/` too. So you should end up with:
```
web-flasher/bin/
  bootloader.bin
  partitions.bin
  boot_app0.bin
  firmware.bin
```

**Serve the page** — Web Serial requires a "secure context," so you can't
just double-click `index.html`. Either:
```bash
cd web-flasher
python -m http.server 8000
# then open http://localhost:8000
```
or push the `web-flasher/` folder to GitHub Pages / Netlify / any HTTPS
host and open it there.

Open the page in **Chrome or Edge on desktop** (Web Serial isn't
supported in Firefox/Safari or on mobile), click **Connect**, pick the
board's serial port, and it'll erase + write the firmware and reboot the
board automatically. Re-run `pio run` and re-copy the three PlatformIO
files any time you change `src/main.cpp`.

---

## 2. Running the host script

### Install dependencies
```bash
cd host
pip install -r requirements.txt
```
If you have an NVIDIA GPU and want GPU usage shown, also run:
```bash
pip install nvidia-ml-py3
```
(AMD/Intel GPU usage isn't wired up here — there's no single cross-vendor
Python API for it. `gpu` will just show `--` on the display without it.)

### Find your board's port
```bash
python monitor.py --list-ports
```

### Get a free weather API key (optional)
Sign up at [openweathermap.org/api](https://openweathermap.org/api) for a
free API key (the free tier is plenty for this).

### Run it
```bash
python monitor.py --port COM5 --weather-key YOUR_KEY --city "Detroit,US"
```
The screen should switch from "Waiting for host connection..." to live
data within a couple seconds. Leave the script running in the background
— close it and the board will show "Host disconnected" after ~8 seconds.

### Run it automatically on startup (optional)
- **Windows:** create a `.vbs` launcher or add a shortcut to
  `shell:startup` that runs `pythonw monitor.py --port COM5 ...`.
- **macOS/Linux:** add a `launchd`/`systemd --user` service, or just an
  entry in your shell profile / cron `@reboot` if it's a headless box.

---

## Protocol reference

The host sends one newline-terminated JSON object per update:
```json
{"cpu":42,"ram":63,"gpu":18,"time":"14:07","date":"Sat Jul 19","temp":24,"weather":"Clouds"}
```
All fields are optional — the firmware just updates whatever it's given.
This makes it easy to extend (e.g. add disk usage, network throughput,
per-core stats) without touching the display code's parsing logic.

## Customizing the layout
All drawing lives in `src/main.cpp` (`drawStaticLayout`, `drawBars`,
`drawClock`, `drawWeather`). Colors are defined as `COL_*` constants near
the top of the file if you want to reskin it.
