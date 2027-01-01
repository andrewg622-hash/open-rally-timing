// v19: защита луча v18, отправка UDP и резервная очередь HTTP в RAM. Без журнала.
/*   ФИНИШНЫЙ СТВОР (приёмная стойка) — ESP32-C3, датчик E3F-R20C1  v19

  Отличие v16 от v15: ДОБАВЛЕН ПУЛЬС «HB» (heartbeat).
    Табло рисует индикацию створа (две точки в правом верхнем углу) во ВСЕХ
    режимах, пока створ раз в 2 секунды присылает UDP-пакет "HB <id>" на
    табло:3333. Тишина 6 секунд — точки гаснут (в любом режиме).
    Раньше створ слал ТОЛЬКО засечки, поэтому точки загорались на 6 с после
    отсечки (подтверждение засечки) и гасли — выглядело как «створ не видит».
    Пульс шлётся всегда, когда есть связь с табло, независимо от ARM/DISARM.

  v15 (сохранено): ПЕРЕПОДКЛЮЧЕНИЕ БЕЗ ПЕРЕЗАГРУЗКИ СТВОРА — новый механизм.
    Раньше (в v12–v14) после пропадания табло прошивка ПОСТОЯННО дёргала Wi-Fi:
    каждые 5/9 с очередная попытка + автоскан эфира каждые 15 с. Для ESP32
    в режиме WIFI_AP_STA это плохой сценарий:
      - начавшееся подключение сбивается очередной попыткой;
      - begin может быть отклонён со статусом "sta is connecting" — станция
        ЗАЛИПАЕТ, и её лечит только перезагрузка створа (то, что ты наблюдал);
      - активный скан эфира ломает попытки подключения.
    Теперь:
      1) AUTO-RECONNECT: WiFi.setAutoReconnect(true). При пропадании табло
         первые RECOVERY_GRACE_MS (30 с) прошивка НИЧЕГО не делает — станция
         сама ищет и возвращает последнюю сеть.
      2) Дальше — перебор вшитых сетей, каждой ПОЛНЫЙ NET_WAIT_MS (10 с),
         пауза перед сменой сети 300 мс (100 мс часто не сбрасывали статус).
      3) ПОСЛЕ ПОЛНОГО ПРОВАЛЬНОГО КРУГА — ПОЛНЫЙ ПРОГРАММНЫЙ СБРОС Wi-Fi
         (WIFI_OFF -> AP_STA -> точки заново). То, что раньше чинилось
         только перезагрузкой створа, теперь делается прошивкой.
      4) АВТОСКАН ЭФИРА УБРАН. Скан остался ТОЛЬКО по кнопке на странице
         (и только когда связи нет и не взведено ARM).
      5) Диагностика на странице: сколько секунд без связи, что сейчас делает
         прошивка (ждёт авто-реконнект / пробует такую-то сеть).
    Ожидание: после перезагрузки табло створ возвращается сам за ~30–80 с
    без перезагрузки створа.

  v14 (сохранено): резервная точка створа — ЯВНО 192.168.9.2 (WiFi.softAPConfig).
  v13 (сохранено): единый таймаут сети в setup и loop; последняя удачная сеть
    ставится первой в списке; мгновенный ресинк времени при восстановлении связи.

  От старых версий (v3–v12) — без изменений:
    выход датчика E3F-R20C1 — ОТКРЫТЫЙ КОЛЛЕКТОР (NPN NO) -> PIN_BEAM = INPUT_PULLUP.
    Полярность: свободный луч -> пин HIGH, перекрытый -> LOW (FALLING).

  ПОДКЛЮЧЕНИЕ E3F-R20C1:
    коричневый -> +12В (отдельный источник), синий -> минус источника,
    минус источника СОЕДИНИТЬ С GND ESP32 (общая земля обязательна),
    чёрный -> GPIO3. Три провода, NC нет.

  СЕТЬ ТАБЛО: три сети ВШИТЫ В ПРОШИВКУ — ***AP_SSID***, ***AP2_SSID***, ***AP3_SSID*** (пароль
  общий ********). Страница — запасной пульт (ARM/DISARM/TEST), кнопки
  сетей и скан эфира.

  Резервная точка ***GATE_AP_SSID*** (пароль ********): страница створа при отсутствии
  сети табло — http://192.168.9.2.

  IP табло = WiFi.gatewayIP(): у SoftAP табло шлюз всегда равен его адресу.

  Время — микросекунды с полуночи (LOCAL), как у табло. Синхронизация от табло
  (/time), при восстановлении связи — немедленно, дальше ресинк раз в 10 минут.

  Засечка отправляется на табло двумя каналами:
    1) UDP-пакет на tabloIP:3333 — мгновенно (единицы мс);
    2) HTTP /mark?t=<мкс>&id=.. с повторами — гарантия доставки.
    Табло отсекает дубли по id.

  ПУЛЬС «HB» (v16): раз в 2 с UDP "HB <номер створа>" на tabloIP:3333.
    Номер створа — константа GATE_ID (финишный = 1). Если у второго/третьего
    створа табло должен различать их — ставь 2 и 3 в их скетчах.

  Светодиод (GPIO2) — индикатор луча: горит, когда луч ловится приёмником.
  v3: lockout 1 с в прерывании. v4: 64-битное время esp_timer.
  v9: PendingMark выше всех функций (ошибка автопрототипов IDE).
  v12: pinMode(PIN_BEAM, INPUT_PULLUP) — под датчик E3F-R20C1 (M18, NPN NO).

  Схема:
    - датчик E3F-R20C1: чёрный -> GPIO3, коричневый -> +12В, синий -> 0В,
      минус источника на GND ESP32.
    - светодиод: анод -> резистор 220-330 Ом -> GPIO2, катод -> GND.
--------------------------------------------------------------------------------------*/

#include <WiFi.h>
#include <WiFiUdp.h>
#include <HTTPClient.h>
#include <Preferences.h>

const int PIN_BEAM = 3;
const int PIN_LED  = 2;
// true  -> при перекрытии луча на пине появляется HIGH (RISING)
// false -> при перекрытии луча на пине появляется LOW  (FALLING)
const bool BEAM_BROKEN_HIGH = false;

// ----- ВШИТЫЕ СЕТИ ТАБЛО: перебираются автоматически при каждом включении -----
const char* BUILDIN_NETS[] = { "***AP_SSID***", "***AP2_SSID***", "***AP3_SSID***" };
const int   BUILDIN_COUNT  = 3;
const char* DEF_PASS = "********";

// ---- v14: резервная точка доступа створа — явный адрес 192.168.9.2 ----
IPAddress AP_LOCAL_IP(192, 168, 9, 2);
const char* AP_SSID = "***GATE_AP_SSID***";
const char* AP_PASS = "********";

// ---- v15: тайминги переподключения ----
const unsigned long NET_WAIT_MS        = 10000;  // полной попытки хватает сети
const unsigned long RECOVERY_GRACE_MS  = 30000;  // столько ждём авто-реконнект, не дёргая Wi-Fi

// ---- v16: пульс «HB» ----
const unsigned long HB_PERIOD_MS = 2000;         // раз в 2 секунды
const int           GATE_ID      = 1;            // номер створа в пакете пульса

// ---- HTTP-очередь (страховка). ВАЖНО: объявлена ВЫШЕ всех функций —
// иначе автопрототипы Arduino IDE ссылаются на ещё не объявленный тип. ----
struct PendingMark {
  int64_t todUs;      // >= 0 -> время створа, < 0 -> табло проставит своё
  String  id;
  int     tries;
};
const int QUEUE_MAX = 12;
PendingMark q[QUEUE_MAX];
int qHead = 0, qCount = 0;
unsigned long lastSendTry = 0;
const int MAX_TRIES = 240;              // 240 * 250 мс = 60 с ретраев при обрыве
const unsigned long RETRY_MS = 250;
const unsigned long HTTP_TIMEOUT_MS = 1000;

Preferences prefs;
String staSsid = "";      // сеть, к которой подключены/подключаемся сейчас
String staPass = "";      // пароль к ней (по умолчанию DEF_PASS)
String wifiMsg = "";

//--------- список сетей: вшитые + добавленные со страницы (до 8) ---------
String netList[8];
int netCount = 0;
int retryIdx = 0;            // по какой из списка идёт текущая попытка связи

// ---- v15: состояние переподключения ----
unsigned long lostMs      = 0;   // момент потери связи (0 — связи нет с загрузки)
unsigned long lastHbMs    = 0;   // v16: момент последнего пульса HB
unsigned long retryStartMs = 0;  // когда начата текущая попытка (0 — не в переборе)
String curRetryNet = "";         // какую сеть сейчас пробуем (для страницы)

//--------------------------------------------------------------------------------------
// Смена целевой сети. ОБЯЗАТЕЛЬНО через disconnect: если WiFi.begin вызвать,
// пока станция ещё в попытке соединения ("sta is connecting"), новая настройка
// отвергается — створ застревал на прошлой сети. Пауза 300 мс: за 100 мс статус
// станции не всегда успевал сброситься (v15).
//--------------------------------------------------------------------------------------
void wifiSwitchTo(const String& ssid, const String& pass)
{
  WiFi.disconnect(false);   // сбросить текущую попытку; AP (***GATE_AP_SSID***) остаётся жить
  delay(300);
  WiFi.begin(ssid.c_str(), pass.c_str());
}

//--------------------------------------------------------------------------------------
// v15: полный программный сброс Wi-Fi. Делается после провального круга по всем
// сетям — раньше этот застрявший статус лечился ТОЛЬКО перезагрузкой створа.
// На ~0.5 с пропадает и точка ***GATE_AP_SSID*** (страница, если открыта, дёрнется —
// автообновление восстановит её).
//--------------------------------------------------------------------------------------
void fullStaReset()
{
  Serial.println("WIFI: polny sbros stancii (posle provalnogo kruga)");
  WiFi.disconnect(false);
  WiFi.mode(WIFI_OFF);
  delay(300);
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAPConfig(AP_LOCAL_IP, AP_LOCAL_IP, IPAddress(255, 255, 255, 0));
  WiFi.softAP(AP_SSID, AP_PASS);
  WiFi.setTxPower(WIFI_POWER_11dBm);
  WiFi.setSleep(false);
  WiFi.setAutoReconnect(true);
}

void saveNets()
{
  prefs.begin("stvor2", false);
  String s = "";
  for (int i = 0; i < netCount; i++) {
    if (i) s += ",";
    s += netList[i];
  }
  prefs.putString("nets", s);
  prefs.end();
}

// вшитые сети — всегда; из памяти добавляем только то, чего ещё нет
void loadNets()
{
  netCount = 0;
  for (int i = 0; i < BUILDIN_COUNT && netCount < 8; i++)
    netList[netCount++] = String(BUILDIN_NETS[i]);

  prefs.begin("stvor2", true);
  String s = prefs.getString("nets", "");
  prefs.end();
  while (s.length() && netCount < 8) {
    int c = s.indexOf(',');
    String one = (c < 0) ? s : s.substring(0, c);
    one.trim();
    if (one.length()) {
      bool dup = false;
      for (int j = 0; j < netCount; j++)
        if (netList[j] == one) { dup = true; break; }
      if (!dup) netList[netCount++] = one;
    }
    if (c < 0) break;
    s = s.substring(c + 1);
  }
}

String savedPass()
{
  prefs.begin("stvor2", true);
  String pw = prefs.getString("pass", "");
  prefs.end();
  return pw.length() ? pw : String(DEF_PASS);
}

// выбранная сеть становится первой в списке; дубликатов нет.
// Если сеть уже первая — NVS не перезаписываем (не жжём флеш зря).
void rememberNet(const String& ssid)
{
  int found = -1;
  for (int i = 0; i < netCount; i++)
    if (netList[i] == ssid) { found = i; break; }
  if (found == 0) return;
  if (found < 0) found = (netCount < 8) ? netCount++ : 7;
  for (int j = found; j > 0; j--) netList[j] = netList[j - 1];
  netList[0] = ssid;
  saveNets();
}

//--------- скан эфира (асинхронный, не блокирует цикл) — ТОЛЬКО по кнопке ---------
String scanSsid[12];
int    scanRssi[12];
int    scanCount = 0;
bool   scanBusy = false;

void startScan()
{
  WiFi.scanNetworks(true, false);
  scanBusy = true;
  Serial.println("Scan: start");
}

void pollScan()
{
  if (!scanBusy) return;
  int n = WiFi.scanComplete();
  if (n == -1) return;               // -1 — скан ещё идёт
  scanBusy = false;                  // -2 (не запускался/отменён) — флаг снимаем
  scanCount = 0;
  if (n < 0) return;
  for (int i = 0; i < n && scanCount < 12; i++) {
    String s = WiFi.SSID(i);
    if (!s.length()) continue;
    bool dup = false;
    for (int j = 0; j < scanCount; j++)
      if (scanSsid[j] == s) {
        dup = true;
        if (scanRssi[j] < WiFi.RSSI(i)) scanRssi[j] = WiFi.RSSI(i);
      }
    if (dup) continue;
    scanSsid[scanCount] = s;
    scanRssi[scanCount] = WiFi.RSSI(i);
    scanCount++;
  }
  WiFi.scanDelete();
  // сильные сети — вперёд
  for (int i = 0; i < scanCount - 1; i++)
    for (int j = i + 1; j < scanCount; j++)
      if (scanRssi[j] > scanRssi[i]) {
        String ts = scanSsid[i]; scanSsid[i] = scanSsid[j]; scanSsid[j] = ts;
        int tr = scanRssi[i]; scanRssi[i] = scanRssi[j]; scanRssi[j] = tr;
      }
  Serial.print("Scan: naydeno setey ");
  Serial.println(scanCount);
}

IPAddress tabloIP;                     // узнаём после подключения = WiFi.gatewayIP()
const unsigned int TABLO_UDP_PORT = 3333;
const unsigned int LASER_UDP_PORT = 3334;   // бродкаст команд лазеру

WiFiServer server(80);
WiFiUDP udp;

// ---- время (синхронизация от табло, всё в мкс) ----
bool     synced = false;
uint64_t baseUs = 0;            // мкс с полуночи на момент синхронизации
int64_t  syncUs = 0;            // esp_timer в момент синхронизации

// ---- засечки ----
volatile bool     markFlag = false;
volatile int64_t  markUs64 = 0;       // ПОЛНЫЕ 64 бита — время фронта
// Shared with ISR, guarded by beamMux. No change to network ARM/DISARM.
volatile bool beamReady = false, beamFault = false;
volatile int64_t beamClearSince = -1, beamRunSince = -1;
unsigned long     lastMarkMs = 0;
volatile bool     armed = false;
bool              laserOnState = false;  // последняя реально отправленная команда

const uint32_t LOCKOUT_US = 1000000;  // 1 секунда: повторы внутри окна игнорируются

bool tabloKnown() { return tabloIP[0] != 0; }

// ================= ОЧЕРЕДЬ =================

void enqueueMark(int64_t todUs, const String& id)
{
  if (qCount >= QUEUE_MAX) {
    Serial.println("HTTP queue full: dropping oldest retry");
    qHead = (qHead + 1) % QUEUE_MAX;
    qCount--;
  }
  q[(qHead + qCount) % QUEUE_MAX].todUs = todUs;
  q[(qHead + qCount) % QUEUE_MAX].id    = id;
  q[(qHead + qCount) % QUEUE_MAX].tries = 0;
  qCount++;
}

// ================= ЗАСЕЧКА =================

portMUX_TYPE beamMux = portMUX_INITIALIZER_UNLOCKED;

void IRAM_ATTR onBeam()
{
  int64_t nowUs = esp_timer_get_time();
  portENTER_CRITICAL_ISR(&beamMux);
  beamClearSince = -1;
  if (beamRunSince < 0) beamRunSince = nowUs;
  if (nowUs - beamRunSince >= 5000000) beamFault = true;
  bool accept = beamReady && !beamFault &&
                (markUs64 == 0 || nowUs - markUs64 >= LOCKOUT_US);
  beamReady = false;
  if (accept) {
    markUs64 = nowUs;
    markFlag = true;
  }
  portEXIT_CRITICAL_ISR(&beamMux);
}

// Only a continuously clear beam can rearm. Every breaking edge restarts
// the clear interval, even if the loop missed the short low pulse.
void serviceBeamGuard()
{
  portENTER_CRITICAL(&beamMux);
  int64_t nowUs = esp_timer_get_time();
  bool broken = (digitalRead(PIN_BEAM) == HIGH) == BEAM_BROKEN_HIGH;
  if (broken) {
    beamClearSince = -1;
    beamReady = false;
    if (beamRunSince < 0) beamRunSince = nowUs;
  } else {
    if (beamClearSince < 0) beamClearSince = nowUs;
    if (nowUs - beamClearSince >= 2000000) {
      beamRunSince = -1;
      beamFault = false;
    }
    beamReady = !beamFault && nowUs - beamClearSince >= 200000;
  }
  if (beamRunSince >= 0 && nowUs - beamRunSince >= 5000000) {
    beamFault = true;
    beamReady = false;
  }
  portEXIT_CRITICAL(&beamMux);
}

void sendUdpMark(int64_t todUs, const String& id)
{
  if (!tabloKnown()) return;              // сети ещё нет — останется HTTP-очередь
  udp.beginPacket(tabloIP, TABLO_UDP_PORT);
  udp.print("M ");
  udp.print(id);
  udp.print(" ");
  if (todUs >= 0) udp.print((unsigned long long)todUs);
  else            udp.print("-1");
  udp.endPacket();
}

// ================= ПУЛЬС «HB» (v16) =================

void sendHb()
{
  if (!tabloKnown()) return;
  udp.beginPacket(tabloIP, TABLO_UDP_PORT);
  udp.print("HB ");
  udp.print(GATE_ID);
  udp.endPacket();
}

void doMark(int64_t us)
{
  String id = String((long long)us);

  if (synced) {
    uint64_t todUs = ((uint64_t)((int64_t)baseUs + (us - syncUs))) % 86400000000ULL;
    sendUdpMark((int64_t)todUs, id);
    enqueueMark((int64_t)todUs, id);
  } else {
    sendUdpMark(-1, id);
    enqueueMark(-1, id);
  }
  lastSendTry = 0;
}

void triggerMark()          // ручная засечка (кнопка TEST)
{
  doMark(esp_timer_get_time());
}

// ================= HTTP-страховка =================

bool sendMarkToTablo(const PendingMark& m)
{
  if (!tabloKnown()) return false;
  HTTPClient http;
  String url = String("http://") + tabloIP.toString() + "/mark";
  if (m.todUs >= 0) url += "?t=" + String((unsigned long long)m.todUs);
  // второй параметр через & (или первый через ?), а не второй "?"
  url += (m.todUs >= 0) ? "&id=" : "?id=";
  url += m.id;
  http.begin(url);
  http.setTimeout(HTTP_TIMEOUT_MS);
  int code = http.GET();
  http.end();
  return (code == 200);
}

void serviceQueue()
{
  if (qCount == 0) return;
  if (millis() - lastSendTry < RETRY_MS) return;
  lastSendTry = millis();

  PendingMark& m = q[qHead];
  m.tries++;
  if (sendMarkToTablo(m)) {
    qHead = (qHead + 1) % QUEUE_MAX;
    qCount--;
    if (qCount > 0) Serial.println("HTTP: podtverzhdeno (v ocheredi " + String(qCount) + ")");
    else            Serial.println("HTTP: podtverzhdeno");
    lastSendTry = 0;
  } else if (m.tries >= MAX_TRIES) {
    Serial.println("HTTP retry limit reached: delivery unconfirmed");
    qHead = (qHead + 1) % QUEUE_MAX;
    qCount--;
  }
}

// ================= КОМАНДЫ ЛАЗЕРУ (UDP-бродкаст) =================

void sendLaser(bool on)
{
  if (!tabloKnown()) {
    Serial.println(on ? "Laser: net seti - ARM ne poslan"
                      : "Laser: net seti - DISARM ne poslan");
    return;
  }
  IPAddress bc = WiFi.localIP();        // /24 сеть табло — бродкаст x.x.x.255
  bc[3] = 255;
  udp.beginPacket(bc, LASER_UDP_PORT);
  udp.print(on ? "L 1" : "L 0");
  udp.endPacket();
  laserOnState = on;
  Serial.println(on ? "Laser: ARM poslan (bc 3334)" : "Laser: DISARM poslan (bc 3334)");
}

// ================= СИНХРОНИЗАЦИЯ ВРЕМЕНИ =================

bool fetchTime(uint64_t &outUs)
{
  if (!tabloKnown()) return false;
  HTTPClient http;
  http.begin(String("http://") + tabloIP.toString() + "/time");
  http.setTimeout(1000);
  int code = http.GET();
  if (code == 200) {
    String resp = http.getString();
    http.end();
    uint64_t us = strtoull(resp.c_str(), nullptr, 10);
    if (us > 0) { outUs = us; return true; }
    return false;
  }
  http.end();
  return false;
}

void trySync()
{
  uint64_t us;
  if (fetchTime(us)) {
    baseUs = us;
    syncUs = esp_timer_get_time();
    synced = true;
    Serial.println("Sync OK");
  } else {
    Serial.println("Sync: tablo ne otvetil");
  }
}

// ================= ПАРАМЕТРЫ URL =================

String getUrlParam(const String& url, const char* name)
{
  String pat = String(name) + "=";
  int p = url.indexOf(pat);
  if (p < 0) return "";
  p += pat.length();
  int e = p;
  while (e < url.length() && url[e] != '&' && url[e] != ' ') e++;
  return url.substring(p, e);
}

int hexVal(char c)
{
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}

String urlDecode(const String& s)
{
  String r;
  r.reserve(s.length());
  for (int i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '+') { r += ' '; }
    else if (c == '%' && i + 2 < s.length()) {
      int hi = hexVal(s[i + 1]);
      int lo = hexVal(s[i + 2]);
      if (hi >= 0 && lo >= 0) { r += (char)((hi << 4) | lo); i += 2; }
      else r += c;
    }
    else r += c;
  }
  return r;
}

// ================= СТРАНИЦА =================

String makePage()
{
  String p = "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n";
  p += "<html><head><meta charset='utf-8'><meta name=viewport content='width=device-width,initial-scale=1'>";
  p += "<title>Stvor</title><style>"
       "body{font-family:monospace;font-size:20px}"
       "a.net{display:block;margin:10px auto;padding:18px 10px;max-width:360px;"
       "font-size:22px;text-align:center;background:#2c6fdb;color:#fff;"
       "border-radius:10px;text-decoration:none}"
       ".hint{background:#ffe9a8;padding:10px;border-radius:8px}"
       ".ok{color:#0a7a2f;font-weight:bold}"
       ".bad{color:#b0413e;font-weight:bold}"
       "a.clr{font-size:15px;color:#888;text-decoration:none}"
       "</style><script>"
       "setInterval(function(){var a=document.activeElement;"
       "if(a&&(a.tagName=='INPUT'||a.tagName=='BUTTON'))return;"
       "location.reload();},5000);"
       "</script></head><body>";

  p += "<h2>Finish stvor v19</h2>";
  p += "<p>Wifi: ";
  p += (WiFi.status() == WL_CONNECTED)
       ? ("<span class='ok'>OK — сеть " + staSsid + ", IP " + WiFi.localIP().toString() + "</span>")
       : String("<span class='bad'>нет связи с табло</span>");
  // ---- v15: диагностика переподключения ----
  if (WiFi.status() != WL_CONNECTED) {
    unsigned long lost = lostMs ? (millis() - lostMs) : 0;
    if (lost < RECOVERY_GRACE_MS) {
      p += "<br>Переподключаюсь автоматически: через " +
           String((RECOVERY_GRACE_MS - lost) / 1000) + " с";
    } else if (retryStartMs && curRetryNet.length()) {
      p += "<br>Пробую сеть: <b>" + curRetryNet + "</b> (" +
           String((millis() - retryStartMs) / 1000) + " с)";
    }
  }
  p += "<br>Tablo: ";
  p += (tabloKnown() ? tabloIP.toString() : String("net seti"));
  p += "<br>Vremya: ";
  p += synced ? "<span class='ok'>sinkhronizirovano</span>" : String("net sinkhronizacii");
  p += "<br>Status: ";
  p += armed ? "<b>VZVEDEN</b>" : "SPUSHEN";
  p += "<br>Laser: ";
  p += laserOnState ? "ON" : "OFF";
  p += "<br>Luch: ";
  p += digitalRead(PIN_BEAM) == HIGH ? "<b>EST</b>" : "NET";
  p += "<br>V ocheredi na tablo: " + String(qCount);
  p += "</p>";

  p += "<p><a href='/arm=1'><button style='font-size:22px;padding:12px 24px'>ARM</button></a> "
       "<a href='/arm=0'><button style='font-size:22px;padding:12px 24px'>DISARM</button></a> "
       "<a href='/test'><button style='font-size:22px;padding:12px 24px'>TEST mark</button></a></p>";

  // ---- СЕТЬ ТАБЛО: кнопки ----
  p += "<h2>Сеть табло</h2>";
  if (WiFi.status() == WL_CONNECTED) {
    p += "<p class='ok'>Подключено к сети: " + staSsid + "</p>";
    p += "<p>Чтобы переключиться, нажмите кнопку другой сети:</p>";
  } else {
    p += "<p class='hint'>Нет связи с табло.<br>"
         "1) Включите табло рядом.<br>"
         "2) Нажмите кнопку с его именем ниже:</p>";
  }

  if (scanBusy) {
    p += "<p>Сканирую эфир... страница обновится сама через пару секунд.</p>";
  } else if (scanCount > 0) {
    p += "<p>Найдено в эфире: " + String(scanCount) + "</p>";
    for (int i = 0; i < scanCount; i++)
      p += "<a class='net' href='/pick?i=" + String(i) + "'>" + scanSsid[i] + "</a>";
  } else {
    p += "<p>Сетей в эфире не видно. Проверьте, что табло включено.</p>";
  }

  if (netCount > 0) {
    p += "<p>Запомнено: " + String(netCount) + " (зелёные — из памяти):</p>";
    for (int i = 0; i < netCount; i++) {
      bool builtin = false;
      for (int j = 0; j < BUILDIN_COUNT; j++)
        if (netList[i] == String(BUILDIN_NETS[j])) { builtin = true; break; }
      p += "<a class='net' style='background:#1a9b45' href='/unet?i=" + String(i) + "'>"
           + netList[i] + "</a> ";
      if (!builtin) p += "<a class='clr' href='/delnet?i=" + String(i) + "'>udalit</a>";
      p += "<br>";
    }
  }

  if (!armed) p += "<p><a class='clr' href='/scan'>pereskanovat efir</a></p>";

  // ручной ввод — запасной вариант, когда скан ничего не нашёл
  if (!scanBusy && scanCount == 0) {
    p += "<h3>Ruchnoy vvod (esli seti net v spiske)</h3>";
    if (wifiMsg.length()) p += "<p><b>" + wifiMsg + "</b></p>";
    p += "<form action='/setwifi' autocomplete='off'>"
         "<input name='ssid' placeholder='SSID' size='16' autocomplete='off' autocapitalize='off' spellcheck='false'> "
         "<input name='pass' type='password' placeholder='parol' size='16' autocomplete='new-password'>"
         " <input type='submit' value='SAVE'></form>";
  }

  p += "</body></html>";
  return p;
}

void handleClient()
{
  WiFiClient client = server.available();
  if (!client) return;

  String req = "";
  unsigned long t0 = millis();
  while (client.connected() && millis() - t0 < 1000) {
    while (client.available()) {
      req += (char)client.read();
      if (req.indexOf("\r\n\r\n") > 0) break;
    }
    if (req.indexOf("\r\n\r\n") > 0) break;
    delay(1);
  }

  String url = "";
  int sp1 = req.indexOf(' ');
  int sp2 = req.indexOf(' ', sp1 + 1);
  if (sp1 >= 0 && sp2 > sp1) url = req.substring(sp1 + 1, sp2);

  if (url.startsWith("/setwifi")) {
    String s = urlDecode(getUrlParam(url, "ssid"));
    String pw = urlDecode(getUrlParam(url, "pass"));
    prefs.begin("stvor2", false);
    if (s.length() > 0) {
      rememberNet(s);
      if (pw.length() > 0) { prefs.putString("pass", pw); staPass = pw; }
      else { prefs.remove("pass"); staPass = DEF_PASS; }
      staSsid = s;
      retryIdx = 0;
      wifiMsg = "sohraneno, podkluchayus k " + s;
      wifiSwitchTo(staSsid, staPass);
      lostMs = millis();
      retryStartMs = millis();
      Serial.print("Wi-Fi: vybrano knopkoy/vruchnuyu ");
      Serial.println(staSsid);
    } else {
      prefs.clear();
      loadNets();
      staSsid = netList[0]; staPass = DEF_PASS;
      retryIdx = 0;
      wifiMsg = "dobavlyaemye seti ochishcheny, vshitye ostalis";
      wifiSwitchTo(staSsid, staPass);
      lostMs = millis();
      retryStartMs = millis();
    }
    prefs.end();
    client.print("HTTP/1.1 302 Found\r\nLocation: /\r\n\r\n");
    client.stop();
    return;
  }

  if (url.startsWith("/pick")) {
    // кнопка сети из скана
    int i = getUrlParam(url, "i").toInt();
    if (i >= 0 && i < scanCount) {
      staSsid = scanSsid[i];
      staPass = DEF_PASS;
      prefs.begin("stvor2", false); prefs.remove("pass"); prefs.end();
      rememberNet(staSsid);
      retryIdx = 0;
      wifiMsg = "podkluchayus k " + staSsid;
      wifiSwitchTo(staSsid, staPass);
      lostMs = millis();
      retryStartMs = millis();
      Serial.print("Pick: "); Serial.println(staSsid);
    }
    client.print("HTTP/1.1 302 Found\r\nLocation: /\r\n\r\n");
    client.stop();
    return;
  }

  if (url.startsWith("/unet")) {
    // кнопка сети из запомненного списка
    int i = getUrlParam(url, "i").toInt();
    if (i >= 0 && i < netCount) {
      staSsid = netList[i];
      staPass = savedPass();
      retryIdx = i + 1;
      wifiMsg = "podkluchayus k " + staSsid;
      wifiSwitchTo(staSsid, staPass);
      lostMs = millis();
      retryStartMs = millis();
      Serial.print("Unet: "); Serial.println(staSsid);
    }
    client.print("HTTP/1.1 302 Found\r\nLocation: /\r\n\r\n");
    client.stop();
    return;
  }

  if (url.startsWith("/delnet")) {
    int i = getUrlParam(url, "i").toInt();
    if (i >= 0 && i < netCount) {
      bool builtin = false;
      for (int j = 0; j < BUILDIN_COUNT; j++)
        if (netList[i] == String(BUILDIN_NETS[j])) { builtin = true; break; }
      if (!builtin) {                      // вшитые сети удалить нельзя
        for (int j = i; j < netCount - 1; j++) netList[j] = netList[j + 1];
        netCount--;
        saveNets();
        wifiMsg = "set udalena iz spiska";
      } else {
        wifiMsg = "vshitye seti ne udalyayutsya";
      }
    }
    client.print("HTTP/1.1 302 Found\r\nLocation: /\r\n\r\n");
    client.stop();
    return;
  }

  if (url.startsWith("/scan")) {
    if (!armed) {
      wifiMsg = "scan zapushchen";
      startScan();
    }
    client.print("HTTP/1.1 302 Found\r\nLocation: /\r\n\r\n");
    client.stop();
    return;
  }

  if (url == "/arm=1") {
    armed = true;
    sendLaser(true);
  } else if (url == "/arm=0") {
    armed = false;
    sendLaser(false);
  } else if (url == "/test") {
    triggerMark();
  }

  client.print(makePage());
  client.stop();
}

// ================= СВЕТОДИОД =================

void updateLed()
{
  bool beamOn = (digitalRead(PIN_BEAM) == HIGH);
  digitalWrite(PIN_LED, beamOn ? HIGH : LOW);
}

// ================= SETUP / LOOP =================

void setup()
{
  Serial.begin(115200);
  Serial.println("Stvor v19");

  pinMode(PIN_BEAM, INPUT_PULLUP);   // v12: открытый коллектор E3F-R20C1 — обязателен pull-up
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, LOW);

  attachInterrupt(digitalPinToInterrupt(PIN_BEAM), onBeam,
                  BEAM_BROKEN_HIGH ? RISING : FALLING);

  loadNets();   // вшитые ***AP_SSID***/***AP2_SSID***/***AP3_SSID*** + добавленные со страницы
  Serial.print("Spisok setey: ");
  for (int i = 0; i < netCount; i++) Serial.print(netList[i] + " ");
  Serial.println();
  staPass = savedPass();
  staSsid = netList[0];

  // WIFI_AP_STA: STA к табло + резервная точка ***GATE_AP_SSID*** для доступа к странице
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAPConfig(AP_LOCAL_IP, AP_LOCAL_IP, IPAddress(255, 255, 255, 0));  // v14
  WiFi.softAP(AP_SSID, AP_PASS);
  WiFi.setTxPower(WIFI_POWER_11dBm);
  WiFi.setSleep(false);           // v15: сон Wi-Fi выключаем — меньше сбоев соединения
  WiFi.setAutoReconnect(true);    // v15: станция сама возвращает последнюю сеть

  // перебираем весь список, каждая сеть — полный NET_WAIT_MS (v14: единый таймаут)
  bool ok = false;
  for (int i = 0; i < netCount && !ok; i++) {
    Serial.print("Proba seti: ");
    Serial.println(netList[i]);
    wifiSwitchTo(netList[i], staPass);
    unsigned long t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < NET_WAIT_MS) delay(100);
    if (WiFi.status() == WL_CONNECTED) {
      staSsid = netList[i];
      ok = true;
    }
  }

  if (ok) {
    Serial.print("Got DHCP IP: ");
    Serial.println(WiFi.localIP());
    tabloIP = WiFi.gatewayIP();
    Serial.print("Tablo IP: ");
    Serial.println(tabloIP);
    // v13: последняя удачная сеть — первой в списке (переживёт перезагрузку)
    rememberNet(staSsid);
    retryIdx = 0;
    lostMs = 0;
    retryStartMs = 0;
  } else {
    // v15: НЕ отключаем станцию — авто-реконнект продолжает пробовать последнюю
    // сеть, а перебор в loop начнётся сразу (grace уже израсходован стартовым кругом).
    Serial.println("No link - polny perbor v loop, AP ***GATE_AP_SSID*** na 192.168.9.2");
    lostMs = millis() - RECOVERY_GRACE_MS;
    retryIdx = 0;
  }

  udp.begin(4444);
  server.begin();
  trySync();
}

void loop()
{
  serviceBeamGuard();
  // ---- светодиод: повторяет состояние луча ----
  updateLed();

  // ---- связь: отслеживаем переходы и обновляем адрес табло ----
  static bool wasConnected = false;
  bool connected = (WiFi.status() == WL_CONNECTED);
  if (connected && !wasConnected) {
    tabloIP = WiFi.gatewayIP();
    Serial.print("Tablo IP: ");
    Serial.println(tabloIP);
    wifiMsg = "";
    lostMs = 0;
    retryStartMs = 0;
    curRetryNet = "";
    lastHbMs = 0;   // v16: связь вернулась — пульс уходит сразу, без ожидания периода
    trySync();   // v13: связь восстановилась — не ждём планового ресинка
  }
  if (!connected && wasConnected) {
    lostMs = millis();
    Serial.println("Svyaz s tablo poteryana - zhdem auto-reconnect");
  }
  wasConnected = connected;

  // ---- v15: переподключение ----
  // Фаза 1: RECOVERY_GRACE_MS после потери связи ничего не дёргаем — встроенный
  // авто-реконнект станции сам возвращает последнюю сеть (это быстрее всего).
  // Фаза 2: перебор вшитых сетей по кругу, каждой полный NET_WAIT_MS.
  // После полного провального круга — fullStaReset() (чинит застрявший статус).
  if (!connected && !scanBusy && netCount > 0) {
    if (lostMs == 0) lostMs = millis();
    if (millis() - lostMs >= RECOVERY_GRACE_MS &&
        (retryStartMs == 0 || millis() - retryStartMs >= NET_WAIT_MS)) {
      retryStartMs = millis();
      String net = netList[retryIdx % netCount];
      curRetryNet = net;
      wifiSwitchTo(net, staPass);
      Serial.println("Retry: " + net);
      retryIdx++;
      if (retryIdx >= netCount) {
        retryIdx = 0;
        fullStaReset();
      }
    }
  }
  pollScan();

  // ---- v16: пульс «HB» — индикация створа на табло во всех режимах ----
  if (connected && millis() - lastHbMs >= HB_PERIOD_MS) {
    lastHbMs = millis();
    sendHb();
  }

  // ---- синхронизация времени: пока не готово, раз в 10 секунд ----
  static unsigned long lastSyncTry = 0;
  if (connected && !synced && millis() - lastSyncTry > 10000) {
    lastSyncTry = millis();
    trySync();
  }

  // ---- ресинк раз в 10 минут: переживаем смену времени на табло ----
  static unsigned long lastResync = 0;
  if (connected && synced && millis() - lastResync > 600000) {
    lastResync = millis();
    uint64_t us;
    if (fetchTime(us)) {
      baseUs = us;
      syncUs = esp_timer_get_time();
      Serial.println("Resync OK");
    }
  }

  // ---- засечки ----
  bool haveMark = false;
  int64_t capturedMark = 0;
  portENTER_CRITICAL(&beamMux);
  if (markFlag) {
    capturedMark = markUs64;
    markFlag = false;
    haveMark = true;
  }
  portEXIT_CRITICAL(&beamMux);
  if (haveMark && millis() - lastMarkMs > 100) {
    lastMarkMs = millis();
    doMark(capturedMark);
  }

  // ---- HTTP-страховка: очередь с повторами ----
  serviceQueue();

  handleClient();
}
