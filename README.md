# ESP32-4848S040 Classical Chess TV

Turn your **AITRIP / Guition ESP32-S3-4848S040** (`4.0" 480x480` RGB565 IPS capacitive touch panel) into a dedicated, low-power **Lichess Classical Chess TV**.

Instead of keeping Wi-Fi continuously open to stream live boards, the device connects **once every 24 hours**, fetches the highest-rated analyzed classical games played in the last 24 hours from Lichess, saves them into flash within a strict memory budget, **purges older games**, and immediately shuts Wi-Fi **OFF** while replaying moves in actual time (`1x` think durations and live ticking clocks).

---

## Features

- **Real-Time (`1x`) Classical Playback**: Uses Lichess per-ply clock timestamps (`clocks[]` + increment) so each move waits the actual time the player spent thinking, with live ticking `MM:SS` clocks.
- **Full Touch Controls**:
  - `|<< PREV` / `NEXT >>|`: Switch to previous or next cached game.
  - `< MOVE` / `MOVE >`: Step backward or forward one half-move at any time.
  - `|| PAUSE` / `> PLAY`: Pause or resume real-time playback.
  - **Board tap**: Toggle the Stockfish best-move suggestion arrow on/off.
  - **Top-bar `%` button**: Cycle backlight brightness (`25%` / `60%` / `95%`).
  - **Top-bar `SYNC` button**: Force an immediate 24-hour refresh from Lichess.
- **Evaluation Bar & Move Analysis**:
  - Vertical Lichess win-probability eval bar (`+1.4`, `-0.8`, `+M3`).
  - Player badges (Title `GM`/`IM`/`FM`, rating, rating diff, game accuracy %, and `?!`/`?`/`??` breakdown).
  - Move judgment pill (`BOOK`, `GOOD`, `INACC`, `MISTAKE`, `BLUNDER`), Stockfish best continuation (`Best: ...`), best-move green arrow on board, live think-time progress bar, recent moves list, and material balance.
- **Memory-Bounded Daily Cache & Automatic Cleanup**:
  - Fetches top 80 classical leaderboard players, filters to players active in the last 24 hours, streams NDJSON games through PSRAM, ranks by `(hasAnalysis, avgRating)`, stores up to `MAX_GAMES_STORED` (20) games within `MAX_CACHE_BYTES` (512 KB, and <= 70% of free LittleFS space), and deletes all previous/expired games on every commit.
- **Battery Conservation**:
  - Wi-Fi radio is powered **OFF** (`WIFI_OFF`) immediately after the daily sync (~99.8% of the day offline).
  - 1 kHz PWM backlight auto-dims to `25%` after 5 minutes of inactivity (any tap wakes the display without triggering an accidental skip).
  - Partial horizontal-band PSRAM framebuffer updates at 1 Hz for clocks & think timer; FreeRTOS idle sleep (`35 ms` loop cadence).

> [!NOTE]
> **IP5306 Battery Power Chip Caveat**: Many `ESP32-4848S040` boards include an IP5306 LiPo PMIC that automatically cuts 5V boost power after ~32 seconds if total load drops below ~45 mA. Because the always-on 4.0" IPS backlight + ST7701 RGB scanout draws ~150–260 mA at normal brightness, the IP5306 stays active during viewing. Do **not** put the MCU into ESP32 deep sleep while running from the onboard IP5306 battery header or the PMIC will shut off power.

---

## Hardware Verified Pinout (`ESP32-4848S040`)

| Subsystem | Pins / Configuration |
| --- | --- |
| MCU & Memory | ESP32-S3-WROOM-1 N16R8 (16 MB QIO Flash, 8 MB OPI PSRAM) |
| ST7701S 3-Wire Init SPI | `CS=39`, `SCK=48`, `MOSI=47` (`st7701_type9_init_operations`) |
| ST7701S RGB565 Bus | `DE=18`, `VSYNC=17`, `HSYNC=16`, `PCLK=21`, `R=11,12,13,14,0`, `G=8,20,3,46,9,10`, `B=4,5,6,7,15` |
| Backlight PWM | `GPIO 38` at **1000 Hz** (do not raise to 20 kHz — fails to start on this panel) |
| GT911 Capacitive Touch | I2C `SDA=19`, `SCL=45` (`0x5D`, polled + software reset; `INT`/`RST` not wired) |
| USB-Serial | CH340 on UART0 (`upload_speed = 460800`, `monitor_speed = 115200`) |

---

## Setup & Flashing

### 1. Configure Wi-Fi (Two Options)

- **Option A — Captive Setup Portal (No Editing Needed)**:
  Leave `WIFI_SSID` empty in `include/config.h`. On first boot without cached games, the screen displays the **`ChessTV-Setup`** Wi-Fi AP (`192.168.4.1`). Connect with your phone/laptop, enter your 2.4 GHz Wi-Fi credentials (and optional Lichess personal token), and tap Save. You can also tap **`WATCH DEMO GAME`** on the screen to jump straight into the embedded GM classical game offline.
- **Option B — Compile-Time Config**:
  Edit [`include/config.h`](include/config.h) (see [`include/config.h.example`](include/config.h.example)) with your `WIFI_SSID` and `WIFI_PASS` (2.4 GHz only — ESP32-S3 does not support 5 GHz Wi-Fi).

### 2. Build & Flash via PlatformIO

Use a **data-capable USB-C cable** (not charge-only). On Windows, install the CH340 USB-serial driver if no COM port appears.

```bash
cd esp32-chess-tv
pio run -e esp32-4848s040 -t upload
pio device monitor -b 115200
```

> Uploads are configured at `460800` baud in [`platformio.ini`](platformio.ini) because `921600` frequently corrupts packets over the onboard CH340 bridge.

### 3. Display Color / Rotation Tuning

- **Inverted Colors**: Some recent `ESP32-4848S040` hardware revisions show inverted colors unless `0x20` (`INVOFF`) is sent after `st7701_type9_init_operations`. `PANEL_SEND_INVOFF` is enabled (`1`) by default in [`include/board_config.h`](include/board_config.h); set it to `0` if your screen shows inverted colors.
- **Touch Orientation**: Adjust `TOUCH_SWAP_XY`, `TOUCH_MIRROR_X`, or `TOUCH_MIRROR_Y` in [`include/board_config.h`](include/board_config.h) if your mounting flips the display.

---

## Running Host Unit Tests

All chess SAN parsing (castling, en passant, promotions, pin disambiguation), Lichess NDJSON parsing, real-time playback, and LittleFS cache ranking/byte-cap/expiry logic run natively on your PC:

```bash
pio test -e native -v
```
