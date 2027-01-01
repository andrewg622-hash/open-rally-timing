# Validation and security

## Completed for this source release

- All three original sketches were preserved separately.
- Embedded Wi-Fi credentials, SSIDs, OTA credentials and cloud token were replaced in the review copies, including repeated mentions in UI text/comments.
- The display's optional cloud folder and preference namespace contained text identical to removed credentials and were changed consistently to neutral labels.
- Private network addresses, GPIO assignments, timing and transport logic were retained.
- No firmware has been flashed or compiled during preparation of this source release.

## Before field use

- Replace placeholders with unique private values in a local copy. Restore or deliberately migrate existing NVS and cloud-folder configuration if upgrading an existing deployment.
- Confirm board/core versions, compile each of the three sketches, and validate on real boards.
- Verify master RTC cold start and loss-of-power behavior, manual external synchronization, local NTP responses, time-zone changes and the 8-byte UART time packet. Ensure display timezone is zero for this local-time NTP convention.
- Verify display pin wiring and OE polarity, RTC startup/recovery and time synchronization, midnight rollover and 1/2 minute interval switching.
- Verify beam polarity, false-start/finish capture, duplicate suppression, prolonged beam blockage and recovery.
- Test Wi-Fi loss, recovery and queue overflow. Verify the effect of a receiver reboot and delayed delivery.
- Compare against a reference clock and measure actual end-to-end timing error under load. Timestamp resolution does not establish accuracy.
- Confirm independent laser transmitter controls and that network addresses are unique.
- Verify offline journal recovery and CSV export, if enabled.

## Security work before public deployment

The current prototype is designed around local networks. The mark and time endpoints and the gate controls are not all authenticated; UDP traffic lacks message authentication. The cloud client uses insecure TLS verification in the current source, and some configuration operations use HTTP query parameters. Public exposure would be unsafe. Keep equipment on an isolated network; review endpoint authentication, token handling, TLS certificate validation and OTA access before any deployment on untrusted networks. Never use the redaction placeholders as real passwords.

No claim of competition certification, safety certification, production readiness or external adoption is made.
