# Open Rally Timing

ESP32-based prototype for a distributed rally timing system. It combines a central master clock, a P10 start/finish display, and a wireless optical finish gate with local event logging and optional CSV export. The aim is to make the hardware and firmware understandable and adaptable for small rally timing teams and motorsport electronics enthusiasts.

**Status:** development prototype. The three sketches have been sanitized for publication; compilation, field reliability and timing accuracy have not been independently measured. No official timing certification is claimed.

## Components

| Sketch | Hardware | Functions |
|---|---|---|
| [RallyDisplay](firmware/RallyDisplay/RallyDisplay.ino) | ESP32-S3 N16R8, two 32×16 P10 HUB12 panels, DS3231 RTC | Clock / Start / Finish modes; 30-second countdown; selectable 1- or 2-minute start intervals; false-start and finish registration; persistent logs; web controls; optional cloud CSV export and OTA updates. |
| [RallyGate](firmware/RallyGate/RallyGate.ino) | ESP32-C3, E3F-R20C1 optical receiver | Timestamped beam interruptions; beam fault/rearm logic; UDP events with HTTP retry queue; heartbeats; Wi-Fi recovery; local web controls. |
| [RallyMaster](firmware/RallyMaster/RallyMaster.ino) | ESP32-C3, DS3231 RTC, 16×2 I2C LCD | Reference clock; manual external NTP synchronization; local NTP service for the display; selectable time zones; serial time packet for an ATmega controller. |

The laser transmitter and external ATmega controller are referenced by the firmware, but their firmware is not included in this archive.

## How it works

The master clock uses a DS3231 and an ESP monotonic timer to serve time on its own Wi-Fi AP (UDP 123). Its external NTP synchronization is manual. The display also uses its own DS3231 as its primary clock, with the ESP timer tracking fractions of a second; it can synchronize manually from the master. The master intentionally encodes local calendar time in its NTP replies, so the display time-zone offset must be zero when using it. The optical receiver joins the display's Wi-Fi network and learns its IP via the gateway. It obtains local time, captures a beam interruption and sends the event via UDP; it also queues an HTTP delivery attempt with the same event ID. The display suppresses recent duplicate IDs and writes the result to LittleFS. A heartbeat every two seconds drives the gate connection indicator.

See [technical notes](docs/TECHNICAL.md) for wiring references and protocol details.

## Development setup

1. Install Arduino IDE and the ESP32 Arduino board package.
2. Select the corresponding ESP32-S3 or ESP32-C3 board. The exact board package version and build options used for the original hardware are not confirmed.
3. For the display and master sketches, install the Adafruit RTClib library. The master also needs a compatible LiquidCrystal_I2C library. The modified DMD32 driver and System5x7 font are embedded in the sketch, so a separate DMD32 library is not needed for this source.
4. Open each sketch from its own directory. Verify pin mapping on your hardware.
5. Set distinct private Wi-Fi and OTA credentials in a **local copy**. Match the gate's built-in network entries to the actual display SSIDs and its station password to the chosen display AP password. Match the display station SSID/password to the master AP credentials. Configure the master external Wi-Fi credentials and, if used, a private cloud token and folder. Do not commit credentials.
6. Compile all three sketches and verify communication on a bench before deploying. The public source must not be flashed directly with placeholder credentials.

See [validation and security notes](docs/VALIDATION.md).

## Licensing

The project is licensed under GNU GPL version 3 (GPL-3.0-only). See [LICENSE](LICENSE). The embedded modified DMD32 driver and System5x7 font come from the GPL-3.0-licensed DMD32 upstream project. The upstream notices remain in the sketch; see [third-party notices](docs/THIRD-PARTY-NOTICES.md).

[Русская документация](README.ru.md)
