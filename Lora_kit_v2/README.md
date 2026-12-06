# Lora_kit_v2: updated gateway firmware for the Makerfabs LoRa Soil Monitoring & Irrigation Kit

This is a community rewrite of the [`Lora_kit`](../Lora_kit) firmware in
[Makerfabs/Makerfabs_3.5TFT_Lora_Controller](https://github.com/Makerfabs/Makerfabs_3.5TFT_Lora_Controller).
It runs on the same hardware (the ESP32 3.5" TFT touch display with the LoRa radio expansion) and talks to the
same LoRa soil moisture sensors and 4-channel relay / MOSFET boxes. It builds with current versions of the
ESP32 Arduino core and libraries.

It started from Makerfabs' code, and several files (`Button`, `LoraNode`, `log_save`, `logo.bmp`) are still
theirs. Thanks to Makerfabs for publishing the original. This fork is not made or supported by Makerfabs, so
please don't send them questions about it.

## What's different from the original `Lora_kit`

**Toolchain**
- Builds on ESP32 Arduino core 3.x (the original needed core 1.0.6), LovyanGFX 1.3, RadioLib 6.5 and ArduinoJson 7.
- Uses the "ESP32 Dev Module" board with its default settings.

**Screen and touch**
- New dark interface at 480 × 320:
  - **Sensors:** a card per sensor with its moisture, status, air temperature and battery, plus an "add" card.
  - **Detail:** stats for one sensor and a moisture trend chart.
  - **Relays:** switch each channel and see whether the box answered.
  - **Settings:** Wi-Fi, IP address, LoRa packet counts, uptime and firmware.
  - An on-screen keypad to add sensors and relay boxes by ID, and confirm dialogs before removing anything.
- Screen saver after a set time without a touch; the touch that wakes the screen doesn't press anything.
- Touch fixes for the FT6236 controller:
  - It stays in active scanning, so the first tap after a quiet spell isn't missed.
  - Nine-point touch calibration (`calib`), saved in flash so it survives restarts and uploads.
  - The touch threshold can be changed (`touch <n>`, or `touchThreshold` in config.txt).

**Sensors and relays**
- Up to 8 soil sensors and 2 relay boxes (4 channels each). Both RELAY4 (type 3) and MOS4 (type 6) boxes work.
- Names for sensors, relay boxes and channels.
- Moisture shown as a percentage, with dry/wet calibration for all sensors or per sensor.
- Sensors that haven't reported for an hour are shown as offline.
- Sensors that report but aren't registered are remembered, so they can be added with one tap.
- Packets without a payload CRC are accepted. Sensors built with older RadioLib versions send them that way,
  and newer RadioLib versions reject them by default.

**Configuration and network**
- All settings live in one JSON file, `config.txt`, on the SD card. Changes made on the screen are saved back
  to it safely: written to a temporary file first, with the previous copy kept until the new one is in place.
- Relay IDs from the original firmware's `mos.txt` are imported once.
- Wi-Fi with DHCP or a fixed IP address, and the clock set over NTP.
- A small web server with:
  - **`/metrics`:** Prometheus metrics for every sensor and relay, plus gateway health;
  - **`/` or `/json`:** the same readings as JSON.
- Serial commands for setup and debugging, and a script that saves the screen as a PNG.

## Hardware

- [ESP32 3.5" TFT Touch (MaTouch, with camera)](https://wiki.makerfabs.com/MaTouch_3.5_TFT_Touch_with_Camera.html)
- [LoRa radio expansion for the ESP32 display](https://www.makerfabs.com/lora-radio-expansion-for-esp32-display.html)
- A micro SD card, FAT32
- Makerfabs LoRa soil moisture sensors and/or LoRa 4-channel relay or MOSFET boxes, as in the
  [LoRa Soil Monitoring & Irrigation Kit](https://www.makerfabs.com/lora-soil-monitoring-irrigation-kit.html)

### LoRa frequency

The radio settings are in `makerfabs_pin.h`. **This fork defaults to 915 MHz** (the original used 434 MHz). Set
`FREQUENCY` to match your radio modules and your local rules: for example `434.0`, `868.0` or `915.0`.
The other settings (bandwidth 125 kHz, spreading factor 9, coding rate 7) must match the sensors' firmware.

## Building

Install with the Arduino IDE Boards and Library managers, or with `arduino-cli`:

| Package | Version tested |
|---|---|
| esp32 by Espressif (board package) | 3.3.12 |
| LovyanGFX | 1.3.0 |
| RadioLib | 6.5.0 |
| ArduinoJson | 7.4.3 |

Newer RadioLib versions change the API and haven't been tested.

Board: **ESP32 Dev Module** with default settings. From this folder:

```bash
arduino-cli compile --fqbn esp32:esp32:esp32 .
```

```bash
arduino-cli upload --fqbn esp32:esp32:esp32:UploadSpeed=115200 -p /dev/cu.usbserial-XXXX .
```

115200 is the upload speed this was tested with.

## SD card

| File | What it's for |
|---|---|
| `/config.txt` | Settings (see below). Start from [`config.example.txt`](config.example.txt). |
| `/logo.bmp` | 480 × 320 splash screen shown at start-up (optional) |
| `/lora_log_soil.txt` | Log of sensor packets, written by the gateway |
| `/lora_log.txt` | Log of relay packets, written by the gateway |
| `/mos.txt` | Relay IDs from the original firmware; imported once if present |

### config.txt

```json
{
  "title": "Soil sensors",
  "ssid": "YOUR_WIFI_NAME",
  "pwd": "YOUR_WIFI_PASSWORD",
  "hostname": "soil-gateway",
  "timezone": 8,
  "screenSaver": 20,
  "adcDry": 880, "adcWet": 480,
  "soilNodes": [ 10001, {"id": 10003, "name": "Tomatoes", "dry": 900, "wet": 470} ],
  "relays": [ {"id": 30001, "name": "Garden", "channels": ["Pump", "Drip line", "Sprinkler", "Lights"]} ]
}
```

| Key | Meaning |
|---|---|
| `title` | Text in the header |
| `ssid`, `pwd` | Wi-Fi network and password. Leave `ssid` empty to run without Wi-Fi. |
| `hostname` | Network name of the gateway |
| `ip`, `gateway`, `subnet`, `dns` | Fixed IP address. Leave them all out to use DHCP. |
| `timezone` | Hours from UTC, for the clock |
| `screenSaver` | Minutes without a touch before the screen goes dark; `0` turns it off. Default 20. |
| `adcDry`, `adcWet` | Raw sensor readings for 0 % and 100 % moisture, for all sensors. Defaults 880 and 480. |
| `touchThreshold` | Optional. How firm a touch must be; lower is more sensitive. |
| `soilNodes` | Sensors: either an ID, or an object with `id`, `name` and optional `dry`/`wet` calibration |
| `relays` | Relay boxes: `id`, `name` and up to 4 `channels` names |

IDs can be written as `10003`, `"010003"` or `"ID010003"`. Sensors and relay boxes can also be added and
removed on the screen; only `soilNodes` and `relays` are rewritten when you do. The touch controller's own
threshold is printed on the serial port at start-up.

If `config.txt` is missing or isn't valid JSON, the gateway starts with defaults and shows the problem on the
Settings screen. If you then add a device on the screen, the unreadable file is kept as `/config.bad` rather
than overwritten.

## Web endpoints and metrics

Once on Wi-Fi, the IP address is shown on the Settings screen.

- `http://<gateway>/metrics`: Prometheus text format
- `http://<gateway>/` or `/json`: JSON

| Metric | Labels | Meaning |
|---|---|---|
| `soil_moisture_percent` | `id`, `name` | Moisture after calibration: 0 dry, 100 wet |
| `soil_moisture_adc` | `id`, `name` | Raw reading; higher is drier |
| `soil_status` | `id`, `name` | 1 soaked, 2 wet, 3 OK, 4 dry, 5 very dry |
| `soil_air_temperature_celsius` | `id`, `name` | From the sensor's AHT10 |
| `soil_air_humidity_percent` | `id`, `name` | From the sensor's AHT10 |
| `soil_battery_volts`, `soil_battery_raw` | `id`, `name` | Battery voltage, and the raw reading it's worked out from |
| `soil_rssi_dbm`, `soil_snr_db` | `id`, `name` | Signal of the last reading |
| `soil_last_seen_seconds` | `id`, `name` | Seconds since the last reading |
| `soil_sensor_online` | `id`, `name` | 1 if the sensor has reported in the last hour |
| `soil_readings_total` | `id`, `name` | Readings since the gateway started |
| `relay_channel_on` | `id`, `device`, `channel`, `name` | 1 when the channel is on, as last reported by the box |
| `relay_last_reply_seconds` | `id`, `device` | Seconds since the box last answered |
| `gateway_info` | `version`, `ip`, `hostname` | Always 1 |
| `gateway_uptime_seconds` | | |
| `gateway_wifi_rssi_dbm` | | |
| `gateway_free_heap_bytes` | | |
| `gateway_lora_up` | | 1 if the LoRa radio started |
| `gateway_lora_packets_total` | | Packets received |
| `gateway_lora_crc_errors_total` | | Damaged packets |
| `gateway_lora_unknown_packets_total` | | Packets from devices that aren't registered |
| `gateway_sensors_registered` | | Sensors in `config.txt` |

`id` is the six-digit device ID, such as `010003`. A sensor's reading metrics appear once it has sent a
reading, and a relay box's once it has answered.

### Prometheus and Grafana

The [`monitoring`](monitoring) folder has examples:

- [`prometheus.yml`](monitoring/prometheus.yml): a scrape config for Prometheus;
- [`soil-gateway.alloy`](monitoring/soil-gateway.alloy): the same for Grafana Alloy;
- [`soil-gateway-dashboard.json`](monitoring/soil-gateway-dashboard.json): a Grafana dashboard with moisture,
  status, air temperature and humidity, battery, signal, relay states and gateway health. Import it in Grafana
  under **Dashboards → New → Import**, then pick your Prometheus data source at the top of the dashboard.

The dashboard expects the scrape job to be called `soil_gateway`, as in the examples.

## Serial commands

Open the serial monitor at 115200 baud, with any line ending.

| Command | What it does |
|---|---|
| `calib` | Calibrate the touch screen: tap the nine crosses. Saved in flash. |
| `calib reset` | Clear the touch calibration |
| `touch` | Print the touch controller settings |
| `touch <n>` | Set the touch threshold until restart |
| `taps` | Toggle tap debugging: each tap is marked on screen and logged |
| `saver`, `saver <min>` | Start the screen saver now, or set its timeout until restart |
| `wake` | Wake the screen |
| `metrics` | Print the Prometheus metrics |
| `save` | Write the current settings to `config.txt` |
| `demo` | Fill the screens with sample sensors and a relay box. Nothing is saved; restart to clear it. |
| `p0` … `p5` | Show the Sensors, Detail, Relays, Settings, Keypad or Confirm page |
| `type <digits>` | Type digits on the Keypad page |
| `shot` | Send the screen over serial (used by `tools/screenshot.py`) |

### Screenshots

```bash
python3 -I tools/screenshot.py /dev/cu.usbserial-XXXX sensors.png demo
```

Each extra argument is sent as a command before the screenshot, so `demo p2` captures the Relays page with
sample data.
Close the serial monitor first. The script needs only Python's standard library.

## Licence

The original Makerfabs repository doesn't state a licence. Makerfabs has been asked to add one, and this
folder will use the same licence once they do. Until then, please check with Makerfabs before reusing their
code outside personal projects.
