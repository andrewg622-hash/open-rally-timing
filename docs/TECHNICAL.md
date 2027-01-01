# Technical notes / Технические сведения

These details are taken from the supplied firmware. They describe the implementation, not measured hardware performance.

## Pin assignments

| Device | Signal | GPIO |
|---|---|---:|
| ESP32-S3 display | P10 OE | 38 |
| | P10 A | 45 |
| | P10 B | 48 |
| | P10 CLK | 12 |
| | P10 LAT | 47 |
| | P10 DATA | 11 |
| | DS3231 SDA | 8 |
| | DS3231 SCL | 9 |
| | Button | 4 |
| ESP32-C3 gate | Optical receiver signal | 3 |
| | Beam status LED | 2 |
| ESP32-C3 master | DS3231 / LCD SDA | 4 |
| | DS3231 / LCD SCL | 5 |
| | UART TX | 6 |
| | UART RX | 7 |
| | NTP sync button | 0 |
| | Send time to MCU button | 1 |
| | Time-zone button | 3 |

The gate code assumes the E3F-R20C1 receiver has an NPN normally-open/open-collector output, with `INPUT_PULLUP` and an active-low beam interruption. Confirm the exact sensor variant and electrical characteristics before wiring. Do not connect external supply voltage to an ESP32 GPIO. The display driver is customized for its panel wiring and OE polarity; validate it on the target panels.

The master uses a 16×2 I2C LCD at address 0x27. Its UART is configured for 38400 baud, 8N1. The source labels it RS232; actual RS-232 signal levels must be interfaced using appropriate hardware.

## Network and event protocols

The master exposes its AP at 192.168.20.100 and listens on UDP 123. The original master AP credentials match the display station settings; the sanitized sketches use the same SSID label. The master can connect to an external Wi-Fi network and serve time independently of that external connection once its RTC has been verified. The display creates an AP at boot; external STA connectivity is started manually. In the supplied sketch the active AP address is 192.168.10.3, while an older comment states 192.168.10.1 and also mentions a laser address ending in .3. The implementation uses the configured value. Verify actual device addresses and avoid collisions before connecting a laser transmitter. The gate uses the display network's gateway address and has its own fallback AP at 192.168.9.2.

| Direction | Transport | Payload / endpoint |
|---|---|---|
| Display → master | UDP 123 | Local time encoded in NTP reply |
| Master → external NTP | UDP 123 | Manual synchronization, public NTP pool |
| Master → ATmega | UART 38400 8N1 | 8-byte calendar packet |
| Gate → display | UDP 3333 | `M <id> <local_us>` |
| Gate → display | UDP 3333 | `HB <gate_id>` every 2 s |
| Gate → display | HTTP | `GET /time` |
| Gate → display | HTTP | `GET /mark?t=<local_us>&id=<id>` or `/mark?id=<id>` for receiver-side timing |
| Gate → laser | UDP broadcast 3334 | `L 1` or `L 0` |

The gate uses microseconds since local midnight after synchronization, with `-1` used in UDP when unsynchronized. The display can then use its own exact-time function, if available. The gate's HTTP retry queue holds up to 12 items in RAM, with up to 240 retry attempts per item and a nominal 250 ms minimum retry interval. Actual duration depends on network timeouts. Queue overflow and retry exhaustion can discard pending items. The display retains a rolling buffer of 8 recent IDs for duplicate suppression, not a permanent globally unique registry.

In the supplied gate firmware the laser is controlled via UDP broadcast; the display's historical comments mention a legacy HTTP laser interface. The transmitter firmware was not provided.

## Timing

- Master: DS3231 holds the local calendar. The ESP monotonic timer estimates fractions from observed RTC second transitions. Manual external NTP sets and verifies the RTC, and the readiness flag is persisted in NVS. User-selectable zones are UTC+5, UTC+4 and UTC+3. The local NTP server deliberately encodes local time rather than conventional UTC; use a zero offset at the display when syncing from the master. The on-wire timestamp precision does not establish synchronization error.
- Display: DS3231 clock authority plus `esp_timer_get_time()` for sub-second fractions between observed RTC transitions. NTP synchronization is manual.
- Gate: HTTP time fetch on connection, periodic refresh every ten minutes after synchronization; captured edge time from the ESP monotonic timer. The source does not establish an end-to-end accuracy bound.
- Beam guard: one-second lockout, continuous clear-beam requirement of 200 ms, fault threshold of 5 s, and 2 s clear time to reset the fault.
- Display modes: clock-only, start countdown (30 s), finish. Configured start intervals are one or two minutes; the current code includes controlled interval switching.
- Event records: LittleFS files `/marks.log` and `/crews.log`. False starts are stored separately and excluded from finish CSV export.
