# ESP32-C6-GEEK — baseline firmware (PlatformIO + ESP-IDF)

LCD + LVGL + Wi-Fi + **three UI pages** switched with the **boot button** (GPIO9, same as Waveshare ESP-IDF `04_button`).

## Screens

| # | Content |
| --- | --- |
| 0 | Greeting, Wi-Fi status, RSSI (auto-refresh every 2 s while this screen is visible) |
| 1 | **I2C sensor checker** — BME280/BMP/BH1750 checks (see `i2c_sensor_hub.c` to add more) |
| 2 | Short help / button legend |

**Button:** short tap = next screen (wraps 0→1→2→0). **Double** = re-run I2C report (useful on screen 1). **Long-press start** = jump to screen 0.

## Layout

| Path | Role |
| --- | --- |
| `src/main.c` | Screens, Wi-Fi flow, RSSI timer, button wiring |
| `src/board_button.c` | `espressif/button` on GPIO9 |
| `src/i2c_sensor_hub.c` | I2C bus + `i2c_sensor_hub_fill_report()` |
| `src/sensor_bench_config.h` | **Edit here:** SDA/SCL pins, I2C speed, which addresses to check (Bosch / BH1750); set `0xFF` to skip a slot |
| `src/wifi_station.c` | STA + RSSI helpers |
| `src/wifi_creds.h` | SSID / password (gitignored template: `wifi_creds.h.example`) |
| `partitions.csv` / `platformio.ini` | Flash + factory size, `monitor_speed = 115200` |

## Build / flash

```bash
pio run -t upload
pio device monitor
```

Open the monitor, then **RESET** the board once if you want the full boot log from the start.

## Dependencies

`src/idf_component.yml` pulls **`espressif/button`** (iot_button) for the same behaviour as the vendor `04_button` example.

## Vendor bundle

`home-devkit-ai/firmware/ESP32-C6-GEEK/ESP32-C6-GEEK-examples-main/`

## Docs (`home-devkit-ai`)

- `docs/devices/esp32-c6-geek-waveshare-notes.md`
- `docs/howto/esp32-c6-geek-i2c-sensor-bench.md` — I2C report fields + extending checks
