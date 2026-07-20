#!/usr/bin/env python3
"""
ESP32 CYD System Monitor — host-side script.

Reads CPU / RAM / GPU usage, local time, and weather, then streams it as
one JSON line per update over USB serial to the CYD, which renders it.

Usage:
    python monitor.py --port COM5 --weather-key YOUR_OWM_KEY --city "Detroit,US"

Run `python monitor.py --list-ports` to find your board's serial port.
"""

import argparse
import json
import sys
import time
from datetime import datetime

import psutil
import serial
import serial.tools.list_ports
import requests

# ---- Optional NVIDIA GPU support ----
try:
    import pynvml
    pynvml.nvmlInit()
    _NVML_HANDLE = pynvml.nvmlDeviceGetHandleByIndex(0)
    HAS_NVML = True
except Exception:
    HAS_NVML = False


def list_ports():
    ports = list(serial.tools.list_ports.comports())
    if not ports:
        print("No serial ports found.")
        return
    print("Available serial ports:")
    for p in ports:
        print(f"  {p.device}  —  {p.description}")


def get_gpu_percent():
    if HAS_NVML:
        try:
            util = pynvml.nvmlDeviceGetUtilizationRates(_NVML_HANDLE)
            return int(util.gpu)
        except Exception:
            return -1
    return -1  # no supported GPU backend found (AMD/Intel not wired up here)


def get_weather(api_key, city, cache):
    """Cache weather for 10 minutes to avoid hammering the API."""
    now = time.time()
    if cache["data"] and now - cache["ts"] < 600:
        return cache["data"]

    if not api_key or not city:
        return {"temp": -999, "desc": "No API key"}

    try:
        url = "https://api.openweathermap.org/data/2.5/weather"
        params = {"q": city, "appid": api_key, "units": "metric"}
        resp = requests.get(url, params=params, timeout=5)
        resp.raise_for_status()
        data = resp.json()
        result = {
            "temp": round(data["main"]["temp"]),
            "desc": data["weather"][0]["main"],
        }
        cache["data"] = result
        cache["ts"] = now
        return result
    except Exception as e:
        print(f"[weather] fetch failed: {e}", file=sys.stderr)
        return cache["data"] or {"temp": -999, "desc": "Unavailable"}


def build_payload(weather_cache, args):
    now = datetime.now()
    payload = {
        "cpu": int(psutil.cpu_percent(interval=None)),
        "ram": int(psutil.virtual_memory().percent),
        "gpu": get_gpu_percent(),
        "time": now.strftime("%H:%M"),
        "date": now.strftime("%a %b %d"),
    }
    weather = get_weather(args.weather_key, args.city, weather_cache)
    payload["temp"] = weather["temp"]
    payload["weather"] = weather["desc"]
    return payload


def main():
    parser = argparse.ArgumentParser(description="Stream system stats to an ESP32 CYD.")
    parser.add_argument("--port", help="Serial port, e.g. COM5 or /dev/ttyUSB0")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--interval", type=float, default=2.0, help="Seconds between updates")
    parser.add_argument("--weather-key", default="", help="OpenWeatherMap API key")
    parser.add_argument("--city", default="", help='City for weather, e.g. "Detroit,US"')
    parser.add_argument("--list-ports", action="store_true", help="List serial ports and exit")
    args = parser.parse_args()

    if args.list_ports:
        list_ports()
        return

    if not args.port:
        print("Error: --port is required (use --list-ports to see options).", file=sys.stderr)
        sys.exit(1)

    weather_cache = {"data": None, "ts": 0}

    print(f"Connecting to {args.port} @ {args.baud}...")
    with serial.Serial(args.port, args.baud, timeout=1) as ser:
        time.sleep(2)  # let the board reset after opening the port
        print("Connected. Streaming data (Ctrl+C to stop)...")
        # Prime psutil's CPU sampling (first call after start is meaningless)
        psutil.cpu_percent(interval=None)
        time.sleep(1)

        try:
            while True:
                payload = build_payload(weather_cache, args)
                line = json.dumps(payload) + "\n"
                ser.write(line.encode("utf-8"))
                print(payload)
                time.sleep(args.interval)
        except KeyboardInterrupt:
            print("\nStopped.")


if __name__ == "__main__":
    main()
