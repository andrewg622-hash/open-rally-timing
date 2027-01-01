# Third-party notices

## DMD32 and System5x7

The display sketch embeds an adapted driver from DMD32, an ESP32 fork of the Freetronics DMD library by Khudhur Alfarhan.

- DMD32 upstream: https://github.com/Qudor-Engineer/DMD32
- Upstream license: https://github.com/Qudor-Engineer/DMD32/blob/main/LICENSE (GNU GPL version 3)
- Embedded font source: https://github.com/Qudor-Engineer/DMD32/blob/main/fonts/SystemFont5x7.h (blob cd2e82e5446c55073151c06c039aa9ca5c479634)
- Original DMD: https://github.com/freetronics/DMD

The 486 numeric entries (including header bytes) in the embedded System5x7 array were compared with the upstream DMD32 font and matched exactly. The font has no separate license declaration in its header; it is distributed within the GPL-3.0 DMD32 repository. The original comments and GPL version 3 notices in the supplied sketch are preserved.

The driver in this project contains adaptations for ESP32-S3, GPIO-driven panel updates, interrupt handling, brightness control, and panel timing. Details of those changes are retained in the source comments.

The project's original firmware is distributed under GPL-3.0-only. The GPL text is included in the repository.

## External libraries

The firmware also uses libraries provided by the ESP32 Arduino platform and the separately installed RTClib and LiquidCrystal_I2C libraries. They are not bundled in this repository; their respective licenses apply.
