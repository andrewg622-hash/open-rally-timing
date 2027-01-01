// Master v29.10.0. DS3231 supplies calendar seconds.
// ESP timer measures only the fraction since an observed RTC transition.
// Button 1 sets RTC from external NTP, 2 sends to ATmega, 3 shifts zone.
// ESP32-C3: SDA=4, SCL=5, RS232 TX=6 RX=7, buttons 0/1/3 to GND.

#include <Wire.h>
#include <RTClib.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <Preferences.h>
#include <LiquidCrystal_I2C.h>
#include <esp_timer.h>
#include <string.h>

LiquidCrystal_I2C lcd(0x27, 16, 2);
RTC_DS3231 rtc;
Preferences prefs;
HardwareSerial rs232(1);

const char* WIFI_SSID = "***EXTERNAL_WIFI_SSID***";
const char* WIFI_PASS = "********";
const char* NTP_SERVER = "pool.ntp.org";
const char* AP_MASTER_SSID = "***STA_SSID***";
const char* AP_MASTER_PASS = "********";

IPAddress apIp(192, 168, 20, 100), apMask(255, 255, 255, 0);
const int zones[] = {5, 4, 3};
const int BTN_NTP = 0, BTN_MCU = 1, BTN_ZONE = 3;
const uint32_t NTP_1900 = 2208988800UL;
WiFiUDP ntpUdp;
int zoneIdx = 0;
bool rtcTrusted = false, ntpListening = false, ntpStatusOk = false;

// An RTC read is associated with a monotonic timestamp. An edge is accepted
// only when two nearby reads show consecutive calendar seconds.
bool havePrevious = false, edgeKnown = false;
uint32_t previousSecond = 0;
int64_t previousSampleUs = 0, edgeUs = 0;
const int64_t MAX_SAMPLE_GAP_US = 40000;

struct ButtonState {
  bool rawHigh = true, stableHigh = true;
  uint32_t changedMs = 0;
};
ButtonState buttonNtp, buttonMcu, buttonZone;
char statusLine[17] = "";
int64_t statusUntilUs = 0;
uint32_t shownSecond = 0;
int shownZone = -1;
uint32_t shownDay = 0;
int shownDateZone = -1;
bool shownTrusted = false, shownNtpOk = false;
bool shownWifi = false, shownWifiKnown = false;

bool readClock(DateTime &value, uint32_t &fractionUs);
bool waitForEdge(DateTime &value);
bool buttonPressed(ButtonState &button, int pin);
void resetCapture();
void connectWiFi();
void showMessage(const char *message);
void syncFromNtp();
void sendToMcu();
void shiftZone();
void handleNtp();

void resetCapture() {
  havePrevious = false;
  edgeKnown = false;
  edgeUs = 0;
}

bool validCalendar(const DateTime &value) {
  return value.year() >= 2024 && value.year() <= 2099 &&
         value.month() >= 1 && value.month() <= 12 &&
         value.day() >= 1 && value.day() <= 31 &&
         value.hour() < 24 && value.minute() < 60 && value.second() < 60;
}

bool readClock(DateTime &value, uint32_t &fractionUs) {
  int64_t start = esp_timer_get_time();
  value = rtc.now();
  int64_t end = esp_timer_get_time();
  int64_t sample = start + (end - start) / 2;
  fractionUs = 0;
  if (!validCalendar(value)) {
    resetCapture();
    return false;
  }
  if (end - start > MAX_SAMPLE_GAP_US) {
    resetCapture();
    return false;
  }
  uint32_t second = value.unixtime();
  if (havePrevious) {
    int64_t gap = sample - previousSampleUs;
    if (gap <= 0) {
      edgeKnown = false;
    } else if (second != previousSecond) {
      // A long gap within the same calendar second does not invalidate
      // an existing edge. A transition across a long gap is uncertain.
      if (second == previousSecond + 1 && gap <= MAX_SAMPLE_GAP_US) {
        edgeUs = previousSampleUs + gap / 2;
        edgeKnown = true;
      } else {
        edgeKnown = false;
      }
    }
  }
  havePrevious = true;
  previousSecond = second;
  previousSampleUs = sample;
  if (!edgeKnown || sample < edgeUs || sample - edgeUs >= 1000000) {
    edgeKnown = false;
    return false;
  }
  fractionUs = (uint32_t)(sample - edgeUs);
  return true;
}

bool waitForEdge(DateTime &value) {
  resetCapture();
  int64_t deadline = esp_timer_get_time() + 2500000;
  uint32_t fraction;
  do {
    if (readClock(value, fraction)) return true;
    delay(1);
  } while (esp_timer_get_time() < deadline);
  return false;
}

// ready=false is committed before an RTC write. RTClib's adjust() also
// clears OSF, so this marker covers interruption or failed verification.
bool setReady(bool ready) {
  if (!prefs.begin("master", false)) return false;
  bool ok = prefs.putBool("rtcReady", ready) == 1;
  prefs.end();
  return ok;
}

bool commitReady(int zone) {
  if (!prefs.begin("master", false)) return false;
  bool ok = prefs.putInt("zone", zone) == sizeof(int32_t);
  if (ok) ok = prefs.putBool("rtcReady", true) == 1;
  prefs.end();
  return ok;
}

void lcdRow(int row, const char *text) {
  char line[17];
  snprintf(line, sizeof(line), "%-16.16s", text);
  lcd.setCursor(0, row);
  lcd.print(line);
}

void showMessage(const char *message) {
  snprintf(statusLine, sizeof(statusLine), "%s", message);
  statusUntilUs = esp_timer_get_time() + 2000000;
  shownZone = -1;
  shownDateZone = -1;
  Serial.println(message);
}

bool buttonPressed(ButtonState &b, int pin) {
  bool high = digitalRead(pin) == HIGH;
  uint32_t now = millis();
  if (high != b.rawHigh) {
    b.rawHigh = high;
    b.changedMs = now;
  }
  if (high != b.stableHigh && (uint32_t)(now - b.changedMs) >= 30) {
    b.stableHigh = high;
    return !high;
  }
  return false;
}

void connectWiFi() {
  bool restartNtp = ntpListening;
  if (restartNtp) {
    ntpUdp.stop();
    ntpListening = false;
  }
  WiFi.disconnect(true);
  delay(200);
  WiFi.mode(WIFI_AP_STA);
  WiFi.setAutoReconnect(false);
  WiFi.setSleep(false);
  WiFi.softAPConfig(apIp, apIp, apMask);
  WiFi.softAP(AP_MASTER_SSID, AP_MASTER_PASS);
  Serial.print("AP: "); Serial.print(AP_MASTER_SSID);
  Serial.print(", IP: "); Serial.println(WiFi.softAPIP());
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  uint32_t start = millis();
  int wifiShownSecond = -1;
  while (WiFi.status() != WL_CONNECTED && (uint32_t)(millis() - start) < 20000) {
    DateTime value;
    uint32_t fraction;
    readClock(value, fraction);
    if (validCalendar(value) && value.second() != wifiShownSecond) {
      wifiShownSecond = value.second();
      char line[17];
      snprintf(line, sizeof(line), "RTC %02u:%02u:%02u",
               value.hour(), value.minute(), value.second());
      lcdRow(0, line);
    }
    delay(20);
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("STA IP: "); Serial.println(WiFi.localIP());
  } else {
    WiFi.mode(WIFI_AP);
    WiFi.setSleep(false);
    Serial.println("STA unavailable; AP only");
  }
  if (restartNtp) {
    ntpListening = ntpUdp.begin(123);
    Serial.println(ntpListening ? "NTP server: UDP 123 OK" : "NTP server: UDP 123 FAIL");
  }
}

// Return UTC at reception and the corresponding monotonic timestamp.
bool externalNtp(uint64_t &epochUs, int64_t &receivedUs) {
  if (WiFi.status() != WL_CONNECTED) return false;
  IPAddress server;
  if (!WiFi.hostByName(NTP_SERVER, server)) return false;
  WiFiUDP client;
  if (!client.begin(2390)) return false;
  uint32_t bestRtt = 0xFFFFFFFFUL;
  uint64_t bestEpoch = 0;
  int64_t bestAt = 0;
  for (int attempt = 0; attempt < 3; ++attempt) {
    uint8_t request[48] = {};
    request[0] = 0x23;
    uint32_t token = (uint32_t)esp_timer_get_time();
    request[40] = 0xE0; request[41] = 0x01;
    request[42] = 0x00; request[43] = 0x01;
    request[44] = token >> 24; request[45] = token >> 16;
    request[46] = token >> 8; request[47] = token;
    if (!client.beginPacket(server, 123)) continue;
    client.write(request, sizeof(request));
    int64_t sent = esp_timer_get_time();
    if (!client.endPacket()) continue;
    int64_t deadline = sent + 1500000;
    while (esp_timer_get_time() < deadline) {
      int length = client.parsePacket();
      if (length >= 48) {
        uint8_t reply[48];
        int n = client.read(reply, sizeof(reply));
        int64_t received = esp_timer_get_time();
        uint32_t rtt = (uint32_t)(received - sent);
        if (n == 48 && client.remoteIP() == server && client.remotePort() == 123 &&
            (reply[0] & 7) == 4 && (reply[0] >> 6) != 3 &&
            reply[1] >= 1 && reply[1] <= 15 &&
            memcmp(reply + 24, request + 40, 8) == 0) {
          uint32_t sec = ((uint32_t)reply[40] << 24) | ((uint32_t)reply[41] << 16) |
                         ((uint32_t)reply[42] << 8) | reply[43];
          uint32_t frac = ((uint32_t)reply[44] << 24) | ((uint32_t)reply[45] << 16) |
                          ((uint32_t)reply[46] << 8) | reply[47];
          uint32_t unixSec = sec - NTP_1900;
          if (unixSec >= 1704067200UL && rtt < bestRtt) {
            bestRtt = rtt;
            bestAt = received;
            bestEpoch = (uint64_t)unixSec * 1000000ULL +
                        (((uint64_t)frac * 1000000ULL) >> 32) + rtt / 2;
          }
        }
        break;
      }
      if (length > 0) client.flush();
      delay(1);
    }
    delay(100);
  }
  client.stop();
  if (!bestEpoch) return false;
  epochUs = bestEpoch;
  receivedUs = bestAt;
  Serial.printf("External NTP OK, RTT=%lu us\n", (unsigned long)bestRtt);
  return true;
}

void syncFromNtp() {
  ntpStatusOk = false;
  showMessage("NTP Sync...");
  uint64_t epoch;
  int64_t received;
  if (!externalNtp(epoch, received)) {
    showMessage("No fresh NTP");
    return;
  }
  bool wasTrusted = rtcTrusted;
  if (!setReady(false)) { showMessage("NVS write FAIL"); return; }
  rtcTrusted = false;
  ntpStatusOk = false;
  uint64_t now = epoch + (uint64_t)(esp_timer_get_time() - received);
  uint64_t target = (now / 1000000ULL + 1) * 1000000ULL;
  int64_t deadline = received + (int64_t)(target - epoch);
  while (esp_timer_get_time() < deadline) {
    int64_t left = deadline - esp_timer_get_time();
    if (left > 2000) delay(1);
    else if (left > 0) delayMicroseconds((uint32_t)(left > 100 ? 100 : left));
  }
  if (esp_timer_get_time() - deadline > 10000) {
    rtcTrusted = wasTrusted && commitReady(zoneIdx);
    showMessage("SYNC timing FAIL");
    return;
  }
  uint32_t localSec = (uint32_t)(target / 1000000ULL + zones[zoneIdx] * 3600UL);
  rtc.adjust(DateTime(localSec));
  resetCapture();
  DateTime check = rtc.now(), edge;
  bool ok = validCalendar(check) && check.unixtime() == localSec &&
            !rtc.lostPower() && waitForEdge(edge);
  if (ok) {
    int64_t phaseErrorUs = edgeUs - (deadline + 1000000LL);
    Serial.printf("RTC edge vs NTP boundary: %lld us\n", (long long)phaseErrorUs);
    if (phaseErrorUs < -50000 || phaseErrorUs > 50000) ok = false;
  }
  if (ok) ok = commitReady(zoneIdx);
  rtcTrusted = ok;
  ntpStatusOk = ok;
  showMessage(ok ? "NTP Sync OK" : "RTC check FAIL");
}

void sendToMcu() {
  if (!rtcTrusted) { showMessage("SYNC N1 needed"); return; }
  DateTime value;
  if (!waitForEdge(value)) { showMessage("RTC edge FAIL"); return; }
  rs232.write((uint8_t)(value.month() + 128));
  rs232.write((uint8_t)value.day());
  rs232.write((uint8_t)(value.year() - 2000));
  rs232.write((uint8_t)value.hour());
  rs232.write((uint8_t)value.minute());
  rs232.write((uint8_t)(value.second() + 64));
  rs232.write((uint8_t)0); rs232.write((uint8_t)0);
  rs232.flush();
  Serial.printf("MCU packet sent, sec=%u\n", value.second());
  showMessage("Sent to MCU");
}

void shiftZone() {
  if (!rtcTrusted) { showMessage("SYNC N1 needed"); return; }
  int next = (zoneIdx + 1) % 3;
  int32_t shift = (zones[next] - zones[zoneIdx]) * 3600L;
  if (!setReady(false)) { showMessage("NVS write FAIL"); return; }
  rtcTrusted = false;
  DateTime edge;
  if (!waitForEdge(edge) || esp_timer_get_time() - edgeUs > 10000) {
    rtcTrusted = commitReady(zoneIdx);
    showMessage("RTC edge FAIL");
    return;
  }
  int64_t oldEdgeUs = edgeUs;
  uint32_t target = (uint32_t)((int64_t)edge.unixtime() + shift);
  rtc.adjust(DateTime(target));  // reset divider just after a raw RTC edge
  resetCapture();
  DateTime check = rtc.now(), nextEdge;
  bool ok = validCalendar(check) && check.unixtime() == target &&
            !rtc.lostPower() && waitForEdge(nextEdge);
  if (ok) {
    int64_t phaseErrorUs = edgeUs - (oldEdgeUs + 1000000LL);
    if (phaseErrorUs < -50000 || phaseErrorUs > 50000) ok = false;
  }
  if (ok) ok = commitReady(next);
  if (ok) { zoneIdx = next; rtcTrusted = true; }
  else ntpStatusOk = false;
  showMessage(ok ? "Zone shifted" : "RTC check FAIL");
}

void handleNtp() {
  if (!ntpListening || !rtcTrusted) return;
  int length = ntpUdp.parsePacket();
  if (length <= 0) return;
  if (length < 48) { ntpUdp.flush(); return; }
  uint8_t packet[48];
  if (ntpUdp.read(packet, sizeof(packet)) != 48) return;
  DateTime value;
  uint32_t fraction;
  if (!readClock(value, fraction)) return;
  // Preserve the existing Master/P10Led convention: RTC local calendar
  // is encoded as the NTP seconds value. P10Led timezone must remain 0.
  uint32_t sec = value.unixtime() + NTP_1900;
  uint32_t frac = (uint32_t)(((uint64_t)fraction << 32) / 1000000ULL);
  packet[0] = 0x24; packet[1] = 2; packet[2] = 6; packet[3] = 0xFA;
  for (int i = 4; i < 16; ++i) packet[i] = 0;
  for (int i = 16; i < 24; ++i) packet[i] = 0;
  memcpy(packet + 24, packet + 40, 8);
  for (int offset = 32; offset <= 40; offset += 8) {
    packet[offset] = sec >> 24; packet[offset + 1] = sec >> 16;
    packet[offset + 2] = sec >> 8; packet[offset + 3] = sec;
    packet[offset + 4] = frac >> 24; packet[offset + 5] = frac >> 16;
    packet[offset + 6] = frac >> 8; packet[offset + 7] = frac;
  }
  ntpUdp.beginPacket(ntpUdp.remoteIP(), ntpUdp.remotePort());
  ntpUdp.write(packet, sizeof(packet));
  ntpUdp.endPacket();
}

void setup() {
  Serial.begin(115200);
  rs232.begin(38400, SERIAL_8N1, 7, 6);
  Wire.begin(4, 5);
  Wire.setTimeout(50);
  pinMode(BTN_NTP, INPUT_PULLUP);
  pinMode(BTN_MCU, INPUT_PULLUP);
  pinMode(BTN_ZONE, INPUT_PULLUP);
  if (!rtc.begin()) {
    Serial.println("RTC not found");
    while (true) delay(1000);
  }
  DateTime boot = rtc.now();
  bool osf = rtc.lostPower(), ready = false;
  if (prefs.begin("master", false)) {
    int savedZone = prefs.getInt("zone", 0);
    if (savedZone >= 0 && savedZone < 3) zoneIdx = savedZone;
    ready = prefs.getBool("rtcReady", false);
    if (osf) prefs.putBool("rtcReady", false);
    prefs.end();
  }
  rtcTrusted = ready && !osf && validCalendar(boot);
  // rtcReady records a previously verified NTP set, not a live connection.
  ntpStatusOk = rtcTrusted;
  Serial.printf("RTC primary: %04u-%02u-%02u %02u:%02u:%02u, OSF=%d, trusted=%d\n",
                boot.year(), boot.month(), boot.day(), boot.hour(), boot.minute(),
                boot.second(), osf, rtcTrusted);
  lcd.init(); lcd.backlight(); lcd.clear();
  lcdRow(0, "Master 29.10.0");
  lcdRow(1, rtcTrusted ? "RTC running" : "SYNC N1 needed");
  connectWiFi();
  ntpListening = ntpUdp.begin(123);
  Serial.println(ntpListening ? "NTP server: UDP 123 OK" : "NTP server: UDP 123 FAIL");
  Serial.println("System ready. v29.10.0: DS3231 primary");
}

void loop() {
  DateTime value;
  uint32_t fraction;
  readClock(value, fraction);
  handleNtp();
  if (buttonPressed(buttonNtp, BTN_NTP)) {
    if (WiFi.status() != WL_CONNECTED) connectWiFi();
    syncFromNtp();
  }
  if (buttonPressed(buttonMcu, BTN_MCU)) sendToMcu();
  if (buttonPressed(buttonZone, BTN_ZONE)) shiftZone();

  readClock(value, fraction);
  bool calendarOk = validCalendar(value);
  uint32_t second = calendarOk ? value.unixtime() : 0;
  bool wifiConnected = WiFi.status() == WL_CONNECTED;
  if (second != shownSecond || shownZone != zoneIdx ||
      shownTrusted != rtcTrusted || shownNtpOk != ntpStatusOk ||
      !shownWifiKnown || shownWifi != wifiConnected) {
    shownSecond = second;
    shownZone = zoneIdx;
    shownTrusted = rtcTrusted;
    shownNtpOk = ntpStatusOk;
    char line[17];
    if (calendarOk) {
      snprintf(line, sizeof(line), "NTP:%-2s %02u:%02u:%02u",
               rtcTrusted && ntpStatusOk ? "OK" : "--",
               value.hour(), value.minute(), value.second());
    } else {
      snprintf(line, sizeof(line), "RTC invalid");
    }
    lcdRow(0, line);
    DateTime afterLcd;
    readClock(afterLcd, fraction);
    uint32_t day = calendarOk ? second / 86400UL : 0;
    if ((statusUntilUs == 0 || esp_timer_get_time() >= statusUntilUs) &&
        (shownDateZone != zoneIdx || shownDay != day ||
         !shownWifiKnown || shownWifi != wifiConnected)) {
      if (calendarOk) snprintf(line, sizeof(line), "%02u.%02u.%02u Z:%d%s", value.day(), value.month(),
                               value.year() % 100, zones[zoneIdx], wifiConnected ? "WF+" : "WF-");
      else snprintf(line, sizeof(line), "SYNC N1 needed");
      lcdRow(1, line);
      shownDay = day;
      shownDateZone = zoneIdx;
      shownWifi = wifiConnected;
      shownWifiKnown = true;
    }
  }
  if (statusUntilUs && esp_timer_get_time() >= statusUntilUs) {
    statusUntilUs = 0;
    shownZone = -1;
    shownDateZone = -1;
  } else if (statusUntilUs) {
    static int64_t displayedUntil = 0;
    if (displayedUntil != statusUntilUs) {
      lcdRow(1, statusLine);
      displayedUntil = statusUntilUs;
    }
  }
  delay(1);
}
