// ***AP_SSID*** | ESP32-S3 N16R8 | P10 | DS3231 | OE 15 us + 30 us
// Local DMD32 and font included. No changes to the installed library.
// P10LedStable: DS3231 primary, manual NTP sync and edge verification.
/*--------------------------------------------------------------------------------------
  Табло на P10 (HUB12) + ESP32-S3 N16R8, ДВЕ панели (32x16, одна над другой).

  ИСТОЧНИК ВРЕМЕНИ: RTC DS3231 (I2C: SDA=GPIO8, SCL=GPIO9). RTC хранит время.
  NTP — ТОЛЬКО ПО КНОПКЕ SYNC NTP (на странице «Настройки», под паролем).

  Роли в сети:
    Табло  — AP ***AP_SSID*** (192.168.10.1) + STA к мастер-часам (точка "***STA_SSID***").
             NTP-сервер по умолчанию — мастер 192.168.20.100 (16.12 (1)).
    Створ  — клиент ***AP_SSID***, 192.168.10.2: UDP "M <id> <мкс>" порт 3333; HTTP /mark, /time.
             ПУЛЬС: раз в 2 с шлёт UDP "HB <n>" — признак жизни (14.12 (28)).
    Лазер  — клиент ***AP_SSID***, 192.168.10.3: GET /laser?on=1|0.

  РЕЖИМЫ: Start / FINISH / KB. Фальстарт — крупное FS до конца отсчёта,
  во флеш ПИШЕТСЯ (пометка F), В ОБЛАКО НЕ ОТПРАВЛЯЕТСЯ.
  Финиш — на экран 10 с, во флеш и журнал.

  ИНДИКАЦИЯ СТВОРА (14.12 (28)-(33)): ДВА светодиода по вертикали в ПРАВОМ
  ВЕРХНЕМ углу (x=31, строки 0-1 и 16-17 на обеих панелях). Рисуется ВО ВСЕХ
  РЕЖИМАХ ЭКРАНА: часы KB, START, отсчёт, FS, показ финиша, заставка при
  включении и экран "--:--" без времени. Отрисовка — централизованная,
  в конце каждого прохода loop(): точка появляется при первом пульсе
  и гаснет сразу (не дожидаясь смены секунды), когда пульса нет 6 с
  (три посылки). Любая засечка тоже обновляет статус створа.

  ИНДИКАЦИЯ МЕЖСТАРТОВОГО ИНТЕРВАЛА: на прежнем месте — правый нижний угол,
  блок 2x2; при 2 мин сверху ещё четыре. Только в цикле Start.

  Панели лицом друг к другу (лицевая — на трассу, задняя — на судью в машине),
  соединены последовательно; картинка дублируется двойным проходом (dy=0, dy=16),
  зеркалирование не требуется (подтверждено визуально 14.12).

  СТРАНИЦА «НАСТРОЙКИ» (14.12 (24)): вход по паролю (по умолчанию ********,
  хранится в NVS, меняется на самой странице). Сессия 10 минут, продлевается
  при каждом действии; «Закрыть настройки» запирает сразу. За паролем:
  блок Time, Wi-Fi (router), SYNC NTP, Time Zone, «Обновление» (OTA) и смена
  пароля. На вкладке Start из служебного — только кнопка «Настройки» и Reboot.

  ОБЛАКО (Яндекс Диск, REST API):
    Двухшаговая загрузка: GET ссылки на uploader, затем PUT файла.
    ОТПРАВКА ИДЁТ В ОТДЕЛЬНОЙ ЗАДАЧЕ FreeRTOS (ядро 0, стек 16 КБ) — основной
    цикл (веб, створ, экран) НЕ БЛОКИРУЕТСЯ на время TLS-соединений.
    СТОРОЖ: если задача не завершилась за 50 с, основной цикл снимает её
    принудительно (vTaskDelete) и пишет статус "зависло - отменено".
    Статус отправки по шагам виден на веб-странице (соединение -> ссылка -> файл).
    Журнал перед отправкой КОПИРУЕТСЯ В ПАМЯТЬ (мьютекс на короткое время),
    сеть и запись флеша друг друга не держат. Дубли UDP/HTTP отсекаются по id.
    Автосинк не чаще 1 раза в 60 с и только если с последней засечки > 10 с.
    Блок Cloud (статус + кнопка «Отправить») — ТОЛЬКО на вкладке FINISH
    (14.12 (25)); автосинк работает в любом режиме независимо от кнопки.
    Токен OAuth хранится в NVS; вшитая константа — запасной вариант, если в NVS
    пусто. ФОРМА ВВОДА ТОКЕНА СТРАНИЦЫ УБРАНА (10.12 (13)); обработчик
    /settoken?tk=... сохранён — токен можно задать и так.

  ФАЙЛ НА ДИСКЕ: имя зависит от СПЕЦУЧАСТКА. На вкладке FINISH появляется
  поле ввода + кнопка OK. Ввели "СУ-1" -> файл "Finish СУ-1.csv" в папке
  /rally-timing. Имя хранится в NVS, переживает питание. Пусто -> finish.csv.
  Имя кодируется в URL (пробелы и кириллица), запрещённые для имени файла
  символы вырезаются. 14.12 (32): ссылка "ubrat imya" со страницы убрана —
  имя снимается запросом /setsu?su= (пустой параметр).

  ЭКИПАЖИ (10.12 (12), (22)): в журнале у каждого финиша И фальстарта есть
  поле ввода номера экипажа. Запись ищется по ТОЧНОМУ времени засечки (мкс).
  Номер хранится в /crews.log на флеше (строки "<мкс> <номер>"), переживает
  питание, при отправке в облако идёт в CSV третьей колонкой
  ("№ — Время — Экипаж"; у финишей без номера колонка пустая).
  Номер можно вписать в любой момент — прямо во время заезда или после.

  ЖУРНАЛ НА СТРАНИЦЕ (10.12 (11)): на вкладке Start — ТОЛЬКО фальстарты,
  на вкладке FINISH — ТОЛЬКО финиши. С 10.12 (22) ФАЛЬСТАРТ ХРАНИТСЯ ВО
  ФЛЕШЕ (marks.log, строка "<мкс> F <время>") и восстанавливается после
  перезагрузки, но В ОБЛАКО НЕ ОТПРАВЛЯЕТСЯ: при сборке CSV строки с
  пометкой F пропускаются. Номер экипажа у фальстарта хранится так же,
  как у финиша; в CSV он не попадает, потому что сам FS не попадает.

  REBOOT /clrlog /sync /ntp /set?* — редиректы. Журнал до 100 записей
  на странице, полный в /marks.log (LittleFS), скачивается с веб-страницы.
  Время с сотыми: формат ЧЧ:ММ:СС.СС (todExact, DS3231 + monotonic fraction).

  Яркость 100/50/ночь: бланк кадров 1/1, 1/2, 1/4 + диммерная пауза 30 мкс.
  Кнопка GPIO4. DMD32.cpp — с правками (IRAM_ATTR, быстрые GPIO, бланк кадров).
  DMD.cpp проверена 14.12: совместима, индикаторы дублируются на обе панели.

  СТРАНИЦА: автообновление каждые 5 с, НО только когда курсор не в поле ввода —
  иначе печать в поля стирается. Автозаполнение браузера в формах отключено.

  ИСТОРИЯ ПРАВОК:
    10.12 (1)-(23) — см. комментарии в коде ниже; краткая история сохранена.
    14.12 (24) СТРАНИЦА «НАСТРОЙКИ»: Wi-Fi (router), SYNC NTP и Time Zone
              убраны со вкладки Start и перенесены на новую страницу
              /settings, вход по паролю (по умолчанию ********, хранится
              в NVS под ключом spw, смена на самой странице, мин. 4 символа).
              Сессия 10 минут, продлевается при каждом действии на странице;
              «Закрыть настройки» запирает сразу, после перезагрузки — снова
              пароль. Редиректы /ntp, /setwifi, /set?tz= при открытой сессии
              ведут обратно в «Настройки», при закрытой — на экран входа.
    14.12 (25) Блок Time перенесён в «Настройки». Блок Cloud — ТОЛЬКО на
              вкладке FINISH; автосинк работает в любом режиме.
    14.12 (26) Блок «Обновление» (OTA) перенесён в «Настройки». Reboot
              остался на вкладке Start.
    14.12 (27) Заголовок «Режим часов» убран с вкладок; слово «Табло» убрано
              (заголовок окна — «Часы»); «Период» -> «Межстартовый интервал».
    14.12 (28) ИНДИКАЦИЯ СТВОРА: пульс "HB" по UDP раз в 2 с от створа,
              табло считает створ живым 6 с. Точка-индикатор (14.12 (29):
              два светодиода по вертикали) в правом верхнем углу.
    14.12 (29) Индикация створа: два светодиода по вертикали в правом
              верхнем углу (вместо одного пикселя в левом).
    14.12 (30)-(31) Индикация межстартового интервала оставлена на прежнем
              месте (правый нижний угол, блок 2x2; 2 мин — ещё четыре
              сверху). Индикация створа — правый верхний угол. Углы
              не пересекаются.
    14.12 (32) Со вкладки FINISH убрана ссылка "ubrat imya" под полем
              спецучастка. Сброс имени — запросом /setsu?su= (пусто).
    14.12 (33) ИНДИКАЦИЯ СТВОРА ВО ВСЕХ РЕЖИМАХ ЭКРАНА: отрисовка убрана из
              отдельных show-функций и сделана централизованной — в конце
              каждого прохода loop() поверх любого кадра. Точка появляется
              сразу при первом пульсе и гаснет сразу по таймауту, не дожидаясь
              перерисовки кадра. Дублируется на обе панели (строки 0-1 и 16-17).
    15.12 (1) RTC DS3231: фазовая запись/чтение времени — регистр пишется
              НА ГРАНИЦЕ СЕКУНДЫ системных часов, чтение ставит системные
              часы В МОМЕНТ переворота регистра RTC (точность единицы мс
              вместо разброса в целую секунду). Липкий флаг OSF: после
              каждой записи времени гасится; при старте OSF при живом
              времени (год >= 2024) НЕ считается потерей — флаг гасится,
              часы продолжают от RTC.
    16.12 (1) ПОЯС UTC+0 ДЛЯ МАСТЕРА: мастер раздаёт по NTP уже ЛОКАЛЬНОЕ
              время — табло больше не добавляет свой пояс поверх. Дефолт
              tzHours = 0, на странице Timezone добавлена кнопка UTC+0,
              обработчик принимает 0/3/4/5. Кнопки UTC+3/4/5 оставлены для
              работы напрямую от роутера/интернета. NTP-сервер по умолчанию
              — мастер (192.168.20.100).
    16.12 (2) NTP ПО КНОПКЕ: СВОЙ ЗАПРОС С ПОВТОРАМИ вместо связки
              configTime + getLocalTime. getLocalTime возвращался СРАЗУ,
              потому что системные часы уже валидны (время из RTC), и в RTC
              писалось СТАРОЕ время, пока SNTP ещё не успел получить ответ
              мастера — отсюда «надо нажать 2-3 раза, чтобы точно». Теперь
              табло шлёт NTP-запрос само (3 попытки, ответ ждём до 2 с),
              из ответа берёт секунды И ДОЛИ СЕКУНДЫ с добавлением половины
              сетевой задержки (на LAN — единицы мс), ставит время и пишет
              его в RTC одним нажатием. Если мастер не ответил — на странице
              честно пишется «NTP не ответил».
    16.12 (3) NTP: ВЫБОР ЛУЧШЕЙ ПОПЫТКИ. Скачки rtt 10..130 мс — это
              «просыпание» радио STA между нажатиями и переключение
              каналов AP/STA (WiFi.setSleep(false) уже стоит в setup()).
              Теперь выполняются ВСЕ 3 попытки, а в RTC ставится время из
              ответа с МИНИМАЛЬНЫМ rtt. Если первая попытка дала rtt <= 15 мс
              — выходим сразу, лишних ожиданий нет. В журнал выводится rtt
              каждой попытки — видно разброс сети.
    16.12 (3) SYNC NTP БЕРЁТ ЛУЧШИЙ ОТВЕТ: все 3 попытки выполняются всегда,
              в RTC ставится ответ с МИНИМАЛЬНЫМ rtt (ранний выход при
              rtt <= 15 мс). Раньше брался первый ответ — на «проснувшемся»
              радио rtt доходил до 130 мс, и эта погрешность уходила в RTC.
              В монитор печатается rtt каждой попытки.
    16.12 (4) ФАЗА RTC В NVS: после КАЖДОЙ записи времени измеряется, на
              сколько мс переворот регистра DS3231 отстаёт от истинной
              границы секунды (фаза разыгрывается заново при каждой записи —
              отсюда «после 10 с выключения отстало на секунду»). Фаза
              хранится в NVS (ключ rtcph) и применяется при старте:
              время встаёт точно БЕЗ SYNC NTP после любого выключения.
              Чтение NVS перенесено ДО setSystemFromRTC() в setup().
    16.12 (5) ПОВТОР Wi-Fi ТОЛЬКО КОГДА СТВОР МОЛЧИТ: попытка STA сканирует
              эфир, точка ***AP_SSID*** прыгает по каналам вслед за STA, лазерный
              створ теряет пакеты — была беспрерывная отсечка (подтверждено
              тестом «otkluchit router»). Теперь STA не трогается, пока
              створ жив (пульс/засечка свежее 6 с); когда створ молчит —
              ретрай каждые 15 с.
    16.12 (6) ОТКЛЮЧЕНИЕ РОУТЕРА НЕ СТИРАЕТ NVS ЦЕЛИКОМ: раньше prefs.clear()
              затирал токен облака, имя спецучастка, пароль страницы и
              сохранённую фазу RTC. Теперь удаляются только ключи ssid/pass.
    16.12 (7) РУЧНАЯ КНОПКА МАСТЕРА: в «Настройках» новый блок «Мастер-часы»
              с кнопками «Подключить» (/master?on=1) и «Отключить»
              (/master?off=1). Отключение ставит флаг в NVS (ключ mastoff):
              STA не поднимается ни при старте, ни ретраями в loop() — табло
              живёт от RTC, точка ***AP_SSID*** стоит на одном канале, створу ничего
              не мешает. Подключение снимает флаг и поднимает STA (если в NVS
              нет роутера — дефолт ***STA_SSID***). Сценарий: зашёл в «Настройки»
              по сети ***AP_SSID*** -> Подключить -> SYNC NTP -> Отключить.
    16.12 (8) ПЕРЕИМЕНОВАНИЕ КНОПОК: «Подключить мастер» -> «Вкл мастер»,
              «Отключить мастер» -> «Выкл мастер» (короче и не путаются:
              вкл — поднимает STA к мастеру, выкл — гасит и ставит флаг
              mastoff в NVS). Подсказка на странице переписана под новые
              названия: Poryadok: VKL ***STA_SSID*** -> SYNC NTP -> VYKL ***STA_SSID***.
    16.12 (9) «ВКЛ МАСТЕР» ВСЕГДА ИДЁТ К МАСТЕРУ: раньше кнопка подключалась
              к тому, что лежит в NVS (сохранённый роутер), и лишь при пустом
              NVS брала ***STA_SSID***/******** — при сохранённом роутере кнопка
              стучалась не в ту сеть. Теперь staSsid/staPass принудительно
              равны WIFI_SSID/WIFI_PASS (***STA_SSID***), эта пара записывается в NVS,
              и после перезагрузки табло само подключается к мастеру (если не
              нажат «Выкл мастер»). Роутерные сети — только через SAVE формы
              Wi-Fi (router), пути подключения больше не пересекаются.
    16.12 (10) СЕТЬ ТОЛЬКО ПО КНОПКЕ: после перезагрузки табло НЕ поднимает
              STA вообще — только точка ***AP_SSID*** (створ подключается сам).
              Wi-Fi появляется только вручную в текущей сессии: «Вкл мастер»
              или SAVE в форме Wi-Fi (router); ретраи тоже только тогда.
              «Выкл мастер» / «otkluchit router» гасят STA и до перезагрузки.
    16.12 (11) ФАЗА ТЕРЯЛАСЬ НА СТАРТЕ: чтение rtcph стояло ПОСЛЕ prefs.end() —
              namespace закрыт, isKey() всегда false, rtcPhaseMs оставался -1 и
              время вставало без компенсации фазы (отставание ровно на 1 с после
              выключения). Чтение перенесено внутрь блока begin/end; если ключа
              нет — печатается подсказка «poyavitsya posle SYNC NTP».
--------------------------------------------------------------------------------------*/

/*--------------------------------------------------------------------------------------

 DMD32.h   - Function and support library for the Freetronics DMD, a 512 LED matrix display
           panel arranged in a 32 x 16 layout.

 Fork of the original DMD library, modified to work on ESP32 (Khudhur Alfarhan).
 Adapted for ESP32-S3-DevKitC-1 with P10 HUB12 panels:
   OE=38, A=45, B=48, CLK=12, LAT=47, DATA=11
 SPI removed: DATA/CLK are driven directly via GPIO registers (bit-bang),
 so the library compiles on ESP32 core 2.x and 3.x alike.

 This program is free software: you can redistribute it and/or modify it under the terms
 of the version 3 GNU General Public License as published by the Free Software Foundation.

--------------------------------------------------------------------------------------*/
#ifndef DMD_H_
#define DMD_H_

//Arduino toolchain header, version dependent
#include "Arduino.h"

// ######################################################################################################################
// ESP32-S3 pins used for the display connection
#define PIN_DMD_nOE      38   // Output Enable, active low
#define PIN_DMD_A        45   // Row select A
#define PIN_DMD_B        48   // Row select B
#define PIN_DMD_CLK      12   // Clock  (S3 FSPI SCK)
#define PIN_DMD_SCLK     47   // Latch
#define PIN_DMD_R_DATA   11   // Data   (S3 FSPI MOSI)
//Chip select pin of another SPI device (if any). We force it HIGH in setup()
//so scanDisplayBySPI() never skips scanning on a floating pin.
#define PIN_OTHER_SPI_nCS 10
// ######################################################################################################################

//DMD I/O pin macros
#define LIGHT_DMD_ROW_01_05_09_13()       	{ digitalWrite( PIN_DMD_B,  LOW ); digitalWrite( PIN_DMD_A,  LOW ); }
#define LIGHT_DMD_ROW_02_06_10_14()       	{ digitalWrite( PIN_DMD_B,  LOW ); digitalWrite( PIN_DMD_A, HIGH ); }
#define LIGHT_DMD_ROW_03_07_11_15()       	{ digitalWrite( PIN_DMD_B, HIGH ); digitalWrite( PIN_DMD_A,  LOW ); }
#define LIGHT_DMD_ROW_04_08_12_16()       	{ digitalWrite( PIN_DMD_B, HIGH ); digitalWrite( PIN_DMD_A, HIGH ); }
#define LATCH_DMD_SHIFT_REG_TO_OUTPUT()	{ digitalWrite( PIN_DMD_SCLK, HIGH ); digitalWrite( PIN_DMD_SCLK,  LOW ); }
#define OE_DMD_ROWS_OFF()                 		{ digitalWrite( PIN_DMD_nOE, LOW  ); }
#define OE_DMD_ROWS_ON()                  		{ digitalWrite( PIN_DMD_nOE, HIGH ); }

//Pixel/graphics writing modes (bGraphicsMode)
#define GRAPHICS_NORMAL	0
#define GRAPHICS_INVERSE	1
#define GRAPHICS_TOGGLE	2
#define GRAPHICS_OR		3
#define GRAPHICS_NOR	4

//drawTestPattern Patterns
#define PATTERN_ALT_0	0
#define PATTERN_ALT_1	1
#define PATTERN_STRIPE_0	2
#define PATTERN_STRIPE_1	3

//display screen (and subscreen) sizing
#define DMD_PIXELS_ACROSS	32      //pixels across x axis (base 2 size expected)
#define DMD_PIXELS_DOWN	16      //pixels down y axis
#define DMD_BITSPERPIXEL		1      //1 bit per pixel
#define DMD_RAM_SIZE_BYTES	((DMD_PIXELS_ACROSS*DMD_BITSPERPIXEL/8)*DMD_PIXELS_DOWN)
                                  // (32x * 1 / 8) = 4 bytes, * 16y = 64 bytes per screen here.
//lookup table for DMD::writePixel to make the pixel indexing routine faster
static byte bPixelLookupTable[8] =
{
   0x80,   //0, bit 7
   0x40,   //1, bit 6
   0x20,   //2. bit 5
   0x10,   //3, bit 4
   0x08,   //4, bit 3
   0x04,   //5, bit 2
   0x02,   //6, bit 1
   0x01    //7, bit 0
};

// Font Indices
#define FONT_LENGTH			0
#define FONT_FIXED_WIDTH		2
#define FONT_HEIGHT			3
#define FONT_FIRST_CHAR		4
#define FONT_CHAR_COUNT 	5
#define FONT_WIDTH_TABLE	6

typedef uint8_t (*FontCallback)(const uint8_t*);


//The main class of DMD library functions
class DMD
{
  public:
    //Instantiate the DMD
    DMD(byte panelsWide, byte panelsHigh);

  //Set or clear a pixel at the x and y location (0,0 is the top left corner)
  void writePixel( unsigned int bX, unsigned int bY, byte bGraphicsMode, byte bPixel );

  //Draw a string
  void drawString( int bX, int bY, const char* bChars, byte length, byte bGraphicsMode);

  //Select a text font
  void selectFont(const uint8_t* font);

  //Draw a single character
  int drawChar(const int bX, const int bY, const unsigned char letter, byte bGraphicsMode);

  //Find the width of a character
  int charWidth(const unsigned char letter);

  //Draw a scrolling string
  void drawMarquee( const char* bChars, byte length, int left, int top);

  //Move the maquee accross by amount
  boolean stepMarquee( int amountX, int amountY);

  //Clear the screen in DMD RAM
  void clearScreen( byte bNormal );

  //Draw or clear a line from x1,y1 to x2,y2
  void drawLine( int x1, int y1, int x2, int y2, byte bGraphicsMode );

  //Draw or clear a circle of radius r at x,y centre
  void drawCircle( int xCenter, int yCenter, int radius, byte bGraphicsMode );

  //Draw or clear a box(rectangle) with a single pixel border
  void drawBox( int x1, int y1, int x2, int y2, byte bGraphicsMode );

  //Draw or clear a filled box(rectangle) with a single pixel border
  void drawFilledBox( int x1, int y1, int x2, int y2, byte bGraphicsMode );

  //Draw the selected test pattern
  void drawTestPattern( byte bPattern );

  //Scan the dot matrix LED panel display, from the RAM mirror out to the display hardware.
  void scanDisplayBySPI();

  private:
    void drawCircleSub( int cx, int cy, int x, int y, byte bGraphicsMode );
    void shiftOutByte(byte b);

    //Mirror of DMD pixels in RAM, ready to be clocked out
    byte *bDMDScreenRAM;

    //Marquee values
    char marqueeText[256];
    byte marqueeLength;
    int marqueeWidth;
    int marqueeHeight;
    int marqueeOffsetX;
    int marqueeOffsetY;

    //Pointer to current font
    const uint8_t* Font;

    //Display information
    byte DisplaysWide;
    byte DisplaysHigh;
    byte DisplaysTotal;
    int row1, row2, row3;

    //scanning pointer into bDMDScreenRAM
    volatile byte bDMDByte;
};

#endif /* DMD_H_ */

#include "soc/gpio_struct.h"
/*
 *
 * System5x7
 *
 *
 * File Name           : System5x7.h
 * Date                : 28 Oct 2008
 * Font size in bytes  : 470
 * Font width          : 5
 * Font height         : 7
 * Font first char     : 32
 * Font last char      : 127
 * Font used chars     : 94
 *
 * The font data are defined as
 *
 * struct _FONT_ {
 *     uint16_t   font_Size_in_Bytes_over_all_included_Size_it_self;
 *     uint8_t    font_Width_in_Pixel_for_fixed_drawing;
 *     uint8_t    font_Height_in_Pixel_for_all_characters;
 *     unit8_t    font_First_Char;
 *     uint8_t    font_Char_Count;
 *
 *     uint8_t    font_Char_Widths[font_Last_Char - font_First_Char +1];
 *                  // for each character the separate width in pixels,
 *                  // characters < 128 have an implicit virtual right empty row
 *
 *     uint8_t    font_data[];
 *                  // bit field of all characters
 */

#include <inttypes.h>
//#include <avr/pgmspace.h>

#ifndef SYSTEM5x7_H
#define SYSTEM5x7_H

#define SYSTEM5x7_WIDTH 5
#define SYSTEM5x7_HEIGHT 7

/*
 * added to allow fontname to match header file name. 
 * as well as keep the old name for backward compability
 */

#define SystemFont5x7 System5x7

const static uint8_t System5x7[] PROGMEM = {
    0x0, 0x0, // size of zero indicates fixed width font, actual length is width * height
    0x05, // width
    0x07, // height
    0x20, // first char
    0x60, // char count
    
    // Fixed width; char width table not used !!!!
    
    // font data
    0x00, 0x00, 0x00, 0x00, 0x00,// (space)
	0x00, 0x00, 0x5F, 0x00, 0x00,// !
	0x00, 0x07, 0x00, 0x07, 0x00,// "
	0x14, 0x7F, 0x14, 0x7F, 0x14,// #
	0x24, 0x2A, 0x7F, 0x2A, 0x12,// $
	0x23, 0x13, 0x08, 0x64, 0x62,// %
	0x36, 0x49, 0x55, 0x22, 0x50,// &
	0x00, 0x05, 0x03, 0x00, 0x00,// '
	0x00, 0x1C, 0x22, 0x41, 0x00,// (
	0x00, 0x41, 0x22, 0x1C, 0x00,// )
	0x08, 0x2A, 0x1C, 0x2A, 0x08,// *
	0x08, 0x08, 0x3E, 0x08, 0x08,// +
	0x00, 0x50, 0x30, 0x00, 0x00,// ,
	0x08, 0x08, 0x08, 0x08, 0x08,// -
	0x00, 0x60, 0x60, 0x00, 0x00,// .
	0x20, 0x10, 0x08, 0x04, 0x02,// /
	0x3E, 0x51, 0x49, 0x45, 0x3E,// 0
	0x00, 0x42, 0x7F, 0x40, 0x00,// 1
	0x42, 0x61, 0x51, 0x49, 0x46,// 2
	0x21, 0x41, 0x45, 0x4B, 0x31,// 3
	0x18, 0x14, 0x12, 0x7F, 0x10,// 4
	0x27, 0x45, 0x45, 0x45, 0x39,// 5
	0x3C, 0x4A, 0x49, 0x49, 0x30,// 6
	0x01, 0x71, 0x09, 0x05, 0x03,// 7
	0x36, 0x49, 0x49, 0x49, 0x36,// 8
	0x06, 0x49, 0x49, 0x29, 0x1E,// 9
	0x00, 0x36, 0x36, 0x00, 0x00,// :
	0x00, 0x56, 0x36, 0x00, 0x00,// ;
	0x00, 0x08, 0x14, 0x22, 0x41,// <
	0x14, 0x14, 0x14, 0x14, 0x14,// =
	0x41, 0x22, 0x14, 0x08, 0x00,// >
	0x02, 0x01, 0x51, 0x09, 0x06,// ?
	0x32, 0x49, 0x79, 0x41, 0x3E,// @
	0x7E, 0x11, 0x11, 0x11, 0x7E,// A
	0x7F, 0x49, 0x49, 0x49, 0x36,// B
	0x3E, 0x41, 0x41, 0x41, 0x22,// C
	0x7F, 0x41, 0x41, 0x22, 0x1C,// D
	0x7F, 0x49, 0x49, 0x49, 0x41,// E
	0x7F, 0x09, 0x09, 0x01, 0x01,// F
	0x3E, 0x41, 0x41, 0x51, 0x32,// G
	0x7F, 0x08, 0x08, 0x08, 0x7F,// H
	0x00, 0x41, 0x7F, 0x41, 0x00,// I
	0x20, 0x40, 0x41, 0x3F, 0x01,// J
	0x7F, 0x08, 0x14, 0x22, 0x41,// K
	0x7F, 0x40, 0x40, 0x40, 0x40,// L
	0x7F, 0x02, 0x04, 0x02, 0x7F,// M
	0x7F, 0x04, 0x08, 0x10, 0x7F,// N
	0x3E, 0x41, 0x41, 0x41, 0x3E,// O
	0x7F, 0x09, 0x09, 0x09, 0x06,// P
	0x3E, 0x41, 0x51, 0x21, 0x5E,// Q
	0x7F, 0x09, 0x19, 0x29, 0x46,// R
	0x46, 0x49, 0x49, 0x49, 0x31,// S
	0x01, 0x01, 0x7F, 0x01, 0x01,// T
	0x3F, 0x40, 0x40, 0x40, 0x3F,// U
	0x1F, 0x20, 0x40, 0x20, 0x1F,// V
	0x7F, 0x20, 0x18, 0x20, 0x7F,// W
	0x63, 0x14, 0x08, 0x14, 0x63,// X
	0x03, 0x04, 0x78, 0x04, 0x03,// Y
	0x61, 0x51, 0x49, 0x45, 0x43,// Z
	0x00, 0x00, 0x7F, 0x41, 0x41,// [
	0x02, 0x04, 0x08, 0x10, 0x20,// "\"
	0x41, 0x41, 0x7F, 0x00, 0x00,// ]
	0x04, 0x02, 0x01, 0x02, 0x04,// ^
	0x40, 0x40, 0x40, 0x40, 0x40,// _
	0x00, 0x01, 0x02, 0x04, 0x00,// `
	0x20, 0x54, 0x54, 0x54, 0x78,// a
	0x7F, 0x48, 0x44, 0x44, 0x38,// b
	0x38, 0x44, 0x44, 0x44, 0x20,// c
	0x38, 0x44, 0x44, 0x48, 0x7F,// d
	0x38, 0x54, 0x54, 0x54, 0x18,// e
	0x08, 0x7E, 0x09, 0x01, 0x02,// f
	0x08, 0x14, 0x54, 0x54, 0x3C,// g
	0x7F, 0x08, 0x04, 0x04, 0x78,// h
	0x00, 0x44, 0x7D, 0x40, 0x00,// i
	0x20, 0x40, 0x44, 0x3D, 0x00,// j
	0x00, 0x7F, 0x10, 0x28, 0x44,// k
	0x00, 0x41, 0x7F, 0x40, 0x00,// l
	0x7C, 0x04, 0x18, 0x04, 0x78,// m
	0x7C, 0x08, 0x04, 0x04, 0x78,// n
	0x38, 0x44, 0x44, 0x44, 0x38,// o
	0x7C, 0x14, 0x14, 0x14, 0x08,// p
	0x08, 0x14, 0x14, 0x18, 0x7C,// q
	0x7C, 0x08, 0x04, 0x04, 0x08,// r
	0x48, 0x54, 0x54, 0x54, 0x20,// s
	0x04, 0x3F, 0x44, 0x40, 0x20,// t
	0x3C, 0x40, 0x40, 0x20, 0x7C,// u
	0x1C, 0x20, 0x40, 0x20, 0x1C,// v
	0x3C, 0x40, 0x30, 0x40, 0x3C,// w
	0x44, 0x28, 0x10, 0x28, 0x44,// x
	0x0C, 0x50, 0x50, 0x50, 0x3C,// y
	0x44, 0x64, 0x54, 0x4C, 0x44,// z
	0x00, 0x08, 0x36, 0x41, 0x00,// {
	0x00, 0x00, 0x7F, 0x00, 0x00,// |
	0x00, 0x41, 0x36, 0x08, 0x00,// }
	0x08, 0x08, 0x2A, 0x1C, 0x08,// ->
	0x08, 0x1C, 0x2A, 0x08, 0x08 // <-
    
};

#endif

#include <WiFi.h>
#include <WiFiUdp.h>
#include <WiFiClientSecure.h>
#include <Preferences.h>
#include <time.h>
#include <sys/time.h>
#include <esp_timer.h>
#include <string.h>
#include <Wire.h>
#include <RTClib.h>
#include <LittleFS.h>
#include <WebServer.h>          // 10.12 (14): OTA через браузер
#include <HTTPUpdateServer.h>   // 10.12 (14): готовый обработчик /update
#include <ArduinoOTA.h>         // 10.12 (14): OTA из Arduino IDE

//--------- Wi-Fi и время ---------
// STA: точка мастер-часов. NTP-сервер — сам мастер (16.12 (1)):
// он раздаёт ЛОКАЛЬНОЕ время, поэтому на табло ставится пояс UTC+0.
// Если табло когда-нибудь будет работать напрямую от роутера/интернета —
// вернуть NTP_SERVER = "pool.ntp.org" и выбрать пояс UTC+3/4/5 в «Настройках».
const char* WIFI_SSID  = "***STA_SSID***";
const char* WIFI_PASS  = "********";
const char* NTP_SERVER = "192.168.20.100";

//--------- Точка доступа ---------
// ДЛЯ ВТОРОГО И ТРЕТЬЕГО ТАБЛО: поменять на "***AP2_SSID***" / "***AP3_SSID***" перед заливкой.
const char* AP_SSID = "***AP_SSID***";
const char* AP_PASS = "********";
IPAddress AP_LOCAL_IP(192, 168, 10, 3);

//--------- Страница «Настройки»: пароль и сессия (14.12 (24)) ---------
const char* SET_PASS_DEFAULT = "********";   // пароль, если в NVS пусто
String setPass = "";          // текущий пароль (из NVS или дефолт)
bool   sessOpen = false;      // сессия настроек открыта
unsigned long sessUntil = 0;  // до какого момента открыта
const unsigned long SESS_MS = 600000UL;   // 10 минут
String sessMsg = "";          // сообщение на странице настроек

bool settingsOpen()
{
  return sessOpen && millis() < sessUntil;
}

//--------- Wi-Fi станция: хранимые настройки ---------
Preferences prefs;
String staSsid = "";
String staPass = "";
String wifiMsg = "—";
String ntpMsg  = "—";

//--------- 16.12 (7): ручное управление подключением к мастер-часам ---------
// true = пользователь нажал «Отключить» в «Настройках»: STA не поднимается
// ни при старте, ни ретраями в loop(), пока не нажмут «Подключить».
// Флаг хранится в NVS (ключ mastoff) и переживает питание.
bool masterOff = false;
// 16.12 (10): STA «хочется» только в текущей сессии — после нажатия
// «Вкл мастер» или SAVE в форме Wi-Fi (router). После перезагрузки
// никакую сеть не поднимаем: табло только точка ***AP_SSID*** (створ её слушает).
bool staWanted = false;

//--------- Облако: Яндекс Диск, REST API ---------
const char* CLOUD_API_HOST = "cloud-api.yandex.net";
const char* CLOUD_DIR      = "/rally-timing/";
const char* CLOUD_TOKEN    = "********";
String cloudToken = "";   // из NVS; если пусто — берём CLOUD_TOKEN

//--------- Спецучасток ---------
String suName = "";       // из NVS; пусто -> файл finish.csv
String suMsg  = "";

String cloudFile()
{
  return suName.length() ? ("Finish " + suName + ".csv") : String("finish.csv");
}

String cloudPathNow()
{
  return String(CLOUD_DIR) + cloudFile();
}

String cloudTokenNow()
{
  return cloudToken.length() ? cloudToken : String(CLOUD_TOKEN);
}

// статус отправки: char-массив вместо String — к нему обращаются два ядра
char syncStatus[80] = "никогда";
volatile bool syncNow = false;                 // кнопка SYNC NOW
volatile TaskHandle_t syncTaskHandle = nullptr;
unsigned long syncStartMs = 0;
unsigned long lastSyncTryMs = 0;               // автосинк не чаще раза в минуту
unsigned long lastMarkMs     = 0;              // время последней принятой засечки
const unsigned long SYNC_TASK_LIMIT = 50000;   // сторож: 50 с на всю отправку

extern DMD dmd;   // 14.12 (34): объявление вперёд — drawGateIndicator ниже его использования

//--------- Створ: пульс и индикация (14.12 (28)-(33)) ---------
unsigned long lastGateSeen = 0;                // когда был последний пульс/засечка
const unsigned long GATE_TIMEOUT = 6000UL;     // 6 с = три пульса по 2 с

bool gateAlive()
{
  return lastGateSeen != 0 && (millis() - lastGateSeen) < GATE_TIMEOUT;
}

// Индикация створа: два светодиода по вертикали в правом верхнем углу,
// дублируется на обе панели (строки 0-1 и 16-17). Рисуется или стирается —
// вызывается в конце каждого прохода loop(), поверх любого кадра.
void drawGateIndicator()
{
  bool on = gateAlive();
  for (int dy = 0; dy <= 16; dy += 16) {
    dmd.writePixel(31, dy + 0, GRAPHICS_NORMAL, on);
    dmd.writePixel(31, dy + 1, GRAPHICS_NORMAL, on);
  }
}

//--------- RTC DS3231 ---------
RTC_DS3231 rtc;
const int PIN_SDA = 8;
const int PIN_SCL = 9;
bool rtcOk = false;

// DS3231 supplies calendar time; the ESP timer measures the fraction.

//--------- Часовой пояс ---------
// 0 = время от NTP уже локальное (мастер раздаёт локальное время) —
// ничего не добавляем (16.12 (1)). 3/4/5 — когда табло берёт время
// напрямую от интернета/роутера.
int tzHours = 0;

//--------- Режим и интервал ---------
bool clockOnly = true;                 // KB по умолчанию после включения
bool finishMode = false;
int  activePeriod = 1;
int  switchMinMark = -1;

const int START_SECONDS = 5;
const int COUNT_SECONDS = 30;
const int SWITCH_FROM   = 6;
const int SWITCH_TO     = 29;
const int FS_WINDOW     = 10;

const int BTN_PIN = 4;

DMD dmd(1, 2);
hw_timer_t * timer = NULL;
WiFiServer server(80);
WiFiUDP udp;

// ---- 10.12 (14): OTA через браузер — отдельный сервер на порту 8080 ----
WebServer updServer(8080);
HTTPUpdateServer httpUpdater;
const unsigned int MARK_UDP_PORT = 3333;

// мьютекс на доступ к флеш-журналу (запись финиша <-> чтение для облака)
SemaphoreHandle_t logMutex = NULL;

// кольцевой буфер последних 8 id засечек (UDP + HTTP) — отсев дублей
String lastMarkIds[8];
int    lastMarkIdx = 0;

bool idSeen(const String& id)
{
  for (int i = 0; i < 8; i++)
    if (lastMarkIds[i].length() > 0 && lastMarkIds[i] == id) return true;
  return false;
}

void idRemember(const String& id)
{
  lastMarkIds[lastMarkIdx] = id;
  lastMarkIdx = (lastMarkIdx + 1) % 8;
}

bool lastColonOn = true;
unsigned long splashUntil = 0;
unsigned long finishShowUntil = 0;

bool fsLatched = false;
bool fsNoStart = false;

volatile byte dmdBrightness = 255;
volatile byte dmdFrameM = 1;
volatile byte dmdFrameK = 1;
byte brightLevel = 0;

//--------- Финиш/фальстарт: журнал ---------
String   lastFinish = "--:--:--.--";
const int MAX_LOG = 100;
uint64_t logTods[MAX_LOG];
uint8_t  logFs[MAX_LOG];
String   logCrew[MAX_LOG];   // 10.12 (12): номер экипажа у финиша
int      logCount = 0;

//--------- Флеш для полного журнала ---------
bool fsOk = false;
const char* LOG_PATH = "/marks.log";
const char* CREWS_PATH = "/crews.log";   // 10.12 (12): номера экипажей
void logWriteFlash(uint64_t tUs, uint8_t fs);   // 10.12 (22): финиши и фальстарты

void IRAM_ATTR triggerScan()
{
  dmd.scanDisplayBySPI();
}

// DS3231 is the clock authority. ESP's monotonic timer only measures the
// fraction between observed RTC transitions. No stored phase correction.
bool p10Trusted = false;
bool p10HaveSample = false, p10HaveAnchor = false;
uint32_t p10PreviousSecond = 0, p10AnchorSecond = 0;
int64_t p10PreviousUs = 0, p10AnchorUs = 0;
const int64_t P10_MAX_EDGE_GAP_US = 40000;
const int64_t P10_MAX_HOLDOVER_US = 15000000;

bool p10ValidCalendar(const DateTime &v)
{
  return v.year() >= 2024 && v.year() <= 2099 &&
         v.month() >= 1 && v.month() <= 12 && v.day() >= 1 && v.day() <= 31 &&
         v.hour() < 24 && v.minute() < 60 && v.second() < 60;
}

void p10ResetCapture()
{
  p10HaveSample = false;
  p10HaveAnchor = false;
}

// Returns a valid calendar separately from the availability of its fraction.
// Short gaps bracket a real edge. During a short pause, retain that edge and
// use the RTC calendar to check the monotonic holdover estimate.
bool p10ReadRtc(DateTime &v, uint32_t &fraction, bool &precise)
{
  fraction = 0;
  precise = false;
  if (!rtcOk) return false;
  int64_t start = esp_timer_get_time();
  v = rtc.now();
  int64_t end = esp_timer_get_time();
  if (!p10ValidCalendar(v)) { p10ResetCapture(); return false; }
  if (end - start > P10_MAX_EDGE_GAP_US) { p10HaveSample = false; return true; }
  int64_t sample = start + (end - start) / 2;
  uint32_t second = v.unixtime();
  if (p10HaveSample) {
    int64_t gap = sample - p10PreviousUs;
    if (gap <= 0 || second < p10PreviousSecond) {
      p10HaveAnchor = false;
    } else if (second != p10PreviousSecond && gap <= P10_MAX_EDGE_GAP_US &&
               second == p10PreviousSecond + 1) {
      p10AnchorUs = p10PreviousUs + gap / 2;
      p10AnchorSecond = second;
      p10HaveAnchor = true;
    }
  }
  p10HaveSample = true;
  p10PreviousSecond = second;
  p10PreviousUs = sample;
  if (!p10HaveAnchor || second < p10AnchorSecond ||
      sample < p10AnchorUs || sample - p10AnchorUs > P10_MAX_HOLDOVER_US) {
    p10HaveAnchor = false;
    return true;
  }
  int64_t predicted = p10AnchorUs + (int64_t)(second - p10AnchorSecond) * 1000000LL;
  int64_t part = sample - predicted;
  // Allow a small mismatch between the RTC and the ESP timer in holdover.
  if (part < -5000 || part > 1004999) { p10HaveAnchor = false; return true; }
  if (part < 0) part = 0;
  if (part > 999999) part = 999999;
  fraction = (uint32_t)part;
  precise = true;
  return true;
}

bool p10WaitEdge(DateTime &value)
{
  p10ResetCapture();
  int64_t deadline = esp_timer_get_time() + 2500000;
  do {
    uint32_t fraction;
    bool precise;
    if (p10ReadRtc(value, fraction, precise) && precise) return true;
    delay(1);
  } while (esp_timer_get_time() < deadline);
  return false;
}

bool p10SetReady(bool ready)
{
  if (!prefs.begin("rallytiming", false)) return false;
  bool ok = prefs.putBool("rtcReady2", ready) == 1;
  prefs.end();
  return ok;
}

// The master encodes its local time in the NTP seconds field. Keep the
// existing convention: tzHours is an additional display offset (normally 0).
bool p10LocalTime(struct tm &out, uint64_t &tod, bool requireFraction)
{
  if (!p10Trusted) return false;
  DateTime raw;
  uint32_t fraction;
  bool precise;
  if (!p10ReadRtc(raw, fraction, precise) || (requireFraction && !precise)) return false;
  int64_t localSec = (int64_t)raw.unixtime() + (int64_t)tzHours * 3600;
  DateTime local((uint32_t)localSec);
  memset(&out, 0, sizeof(out));
  out.tm_year = local.year() - 1900;
  out.tm_mon = local.month() - 1;
  out.tm_mday = local.day();
  out.tm_hour = local.hour();
  out.tm_min = local.minute();
  out.tm_sec = local.second();
  out.tm_wday = local.dayOfTheWeek();
  tod = ((uint64_t)out.tm_hour * 3600 + out.tm_min * 60 + out.tm_sec) * 1000000ULL;
  if (precise) tod += fraction;
  return true;
}

void applyTimezone()
{
  // The display offset is applied in p10LocalTime. Do not start background SNTP.
  Serial.printf("Display timezone offset: %+d\n", tzHours);
}

bool todValid(uint64_t &out)
{
  struct tm t;
  if (!p10LocalTime(t, out, false)) return false;
  out = (out / 1000000ULL) * 1000000ULL;
  return true;
}

bool todExact(uint64_t &out)
{
  struct tm t;
  return p10LocalTime(t, out, true);
}

// Poll the RTC at most once per 3 ms for the display. Event timestamps
// bypass this cache and read the RTC directly.
bool p10DisplayTime(struct tm &out)
{
  static int64_t lastPoll = 0;
  static struct tm cached;
  static bool valid = false;
  int64_t now = esp_timer_get_time();
  if (!p10Trusted) { valid = false; lastPoll = 0; return false; }
  if (lastPoll == 0 || now - lastPoll >= 3000) {
    uint64_t unused;
    valid = p10LocalTime(cached, unused, false);
    lastPoll = now;
  }
  if (valid) out = cached;
  return valid;
}

// Keep the ESP wall clock as a compatibility copy for libraries only.
// All display and timing paths read the RTC through p10LocalTime.
void p10MirrorSystem(const DateTime &raw, uint32_t fraction)
{
  struct timeval tv;
  tv.tv_sec = (time_t)raw.unixtime();
  tv.tv_usec = fraction;
  settimeofday(&tv, nullptr);
}

String p10RtcStatus()
{
  if (!rtcOk) return "RTC не найден";
  if (rtc.lostPower()) return "OSF=1: RTC сообщила о потере питания; нужен SYNC NTP";
  DateTime raw = rtc.now();
  if (!p10ValidCalendar(raw)) return "Неверная дата RTC; нужен SYNC NTP";
  if (!p10Trusted) return "Дата RTC есть, время не подтверждено; нужен SYNC NTP";
  return "RTC OK, время доступно";
}

void p10StartClock(bool ready, bool hasReady)
{
  bool osf = rtcOk && rtc.lostPower();
  Serial.printf("RTC boot: found=%d OSF=%d ready=%d key=%d\n", rtcOk, osf, ready, hasReady);
  if (rtcOk) {
    DateTime raw = rtc.now();
    Serial.printf("RTC calendar: %04u-%02u-%02u %02u:%02u:%02u valid=%d\n",
                  raw.year(), raw.month(), raw.day(), raw.hour(), raw.minute(), raw.second(),
                  p10ValidCalendar(raw));
  }
  if (osf && ready) p10SetReady(false);
  // An older sketch has no rtcReady2 key. Preserve its valid RTC time.
  // An existing false key still means an interrupted/unverified write.
  bool calendarOk = rtcOk && !osf && p10ValidCalendar(rtc.now());
  p10Trusted = calendarOk && (ready || !hasReady);
  if (p10Trusted && !hasReady) p10SetReady(true);
  p10ResetCapture();
  if (!p10Trusted) {
    ntpMsg = p10RtcStatus();
    Serial.println("RTC time unconfirmed; connect master and use SYNC NTP");
    return;
  }
  DateTime edge;
  if (p10WaitEdge(edge)) p10MirrorSystem(edge, 0);
  ntpMsg = "RTC OK (после NTP)";
  Serial.println("DS3231 primary; restored from RTC");
}


String todString(uint64_t us)
{
  uint64_t day = us % 86400000000ULL;
  uint32_t ms = (uint32_t)(day / 1000);
  char buf[20];
  snprintf(buf, sizeof(buf), "%02u:%02u:%02u.%02u",
           (unsigned)(ms / 3600000), (unsigned)((ms / 60000) % 60),
           (unsigned)((ms / 1000) % 60), (unsigned)((ms % 1000) / 10));
  return String(buf);
}

//--------- Параметр из URL (?name=... или &name=...) ---------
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

//--------------------------------------------------------------------------------------
// Разбор URL-кодирования: %20 -> пробел, %XX -> символ, + -> пробел.
//--------------------------------------------------------------------------------------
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

//--------------------------------------------------------------------------------------
// Кодирование пути для GET-запроса: пробелы, кириллица и прочие символы -> %XX.
// Слэш "/" оставляем как есть — это разделитель пути.
//--------------------------------------------------------------------------------------
String urlEncodePath(const String& s)
{
  String r;
  r.reserve(s.length() * 3 + 8);
  const char* hd = "0123456789ABCDEF";
  for (int i = 0; i < s.length(); i++) {
    unsigned char c = (unsigned char)s[i];
    bool plain = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
                 (c >= 'a' && c <= 'z') || c == '-' || c == '_' ||
                 c == '.' || c == '~' || c == '/';
    if (plain) r += (char)c;
    else {
      r += '%';
      r += hd[(c >> 4) & 0xF];
      r += hd[c & 0xF];
    }
  }
  return r;
}

//--------------------------------------------------------------------------------------
// Экранирование значения для атрибута value='...' в HTML (10.12 (12)).
//--------------------------------------------------------------------------------------
String htmlEscape(const String& s)
{
  String r;
  r.reserve(s.length() + 8);
  for (int i = 0; i < s.length(); i++) {
    char c = s[i];
    if      (c == '&') r += "&amp;";
    else if (c == '<') r += "&lt;";
    else if (c == '>') r += "&gt;";
    else if (c == '"') r += "&quot;";
    else r += c;
  }
  return r;
}

//--------------------------------------------------------------------------------------
// Позиция засечки внутри цикла по ЕЁ СОБСТВЕННОМУ времени.
// Окно фальстарта: последние FS_WINDOW секунд отсчёта (цифры 10..1).
//--------------------------------------------------------------------------------------
bool isPreStartMark(uint64_t tUs)
{
  uint64_t day = tUs % 86400000000ULL;
  uint32_t sec = (uint32_t)(day / 1000000ULL);
  int minute = (int)((sec / 60) % 60);
  if (activePeriod == 2 && minute == switchMinMark) return false;
  int cs = (int)((sec / 60) % activePeriod) * 60 + (int)(sec % 60);
  int cycleLen = activePeriod * 60;
  return (cs >= cycleLen - FS_WINDOW) && (cs <= cycleLen - 1);
}

void setSyncStatus(const char* fmt, int v)
{
  snprintf(syncStatus, sizeof(syncStatus), fmt, v);
}

//--------------------------------------------------------------------------------------
// Фальстарт: крупное FS по центру. Горит до конца отсчёта (fsLatched),
// в фазу START вместо заставки идут часы (fsNoStart).
//--------------------------------------------------------------------------------------
void fsTrigger(uint64_t tUs)
{
  if (fsLatched) return;
  fsLatched = true;
  fsNoStart = true;

  logWriteFlash(tUs, 1);   // 10.12 (22): фальстарт храним во флеше

  for (int i = MAX_LOG - 1; i > 0; i--) {
    logTods[i] = logTods[i - 1];
    logFs[i]   = logFs[i - 1];
    logCrew[i] = logCrew[i - 1];
  }
  logTods[0] = tUs;
  logFs[0]   = 1;
  logCrew[0] = "";
  logCount = min(logCount + 1, MAX_LOG);

  if (millis() >= splashUntil) showFS();
  Serial.print("FALSE START: ");
  Serial.println(todString(tUs));
}

//--------------------------------------------------------------------------------------
// Единая точка приёма засечки (UDP и HTTP). Дубль по id пропускаем.
// Режим FINISH -> финиш. Режим Start (цикл) -> только окно фальстарта.
// KB -> створ не слушается. Засечка тоже подтверждает живость створа (14.12 (33)).
//--------------------------------------------------------------------------------------
void processMark(uint64_t tUs, const String& id)
{
  if (tUs == 0) return;
  if (id.length() > 0) {
    if (idSeen(id)) return;
    idRemember(id);
  }
  lastMarkMs = millis();
  lastGateSeen = millis();     // 14.12 (33): засечка = створ жив

  if (clockOnly) {
    Serial.println("Mark ignor (KB)");
    return;
  }

  if (finishMode) {
    // ---- финиш: во флеш + журнал + экран ----
    logWriteFlash(tUs, 0);

    for (int i = MAX_LOG - 1; i > 0; i--) {
      logTods[i] = logTods[i - 1];
      logFs[i]   = logFs[i - 1];
      logCrew[i] = logCrew[i - 1];
    }
    logTods[0] = tUs;
    logFs[0]   = 0;
    logCrew[0] = "";
    logCount = min(logCount + 1, MAX_LOG);

    lastFinish = todString(tUs);
    finishShowUntil = millis() + 10000;
    if (millis() >= splashUntil) showFinish(tUs);
    Serial.print("MARK: ");
    Serial.println(lastFinish);
    return;
  }

  // ---- режим Start (цикл): слушаем только окно фальстарта ----
  if (isPreStartMark(tUs)) fsTrigger(tUs);
  else Serial.println("Mark vne start-okna - ignor");
}

//--------------------------------------------------------------------------------------
// Читаем из флеша последние MAX_LOG засечек.
//--------------------------------------------------------------------------------------
void loadLogFromFlash()
{
  if (!fsOk) return;
  File f = LittleFS.open(LOG_PATH, "r");
  if (!f) return;

  int total = 0;
  uint64_t tmp[MAX_LOG];
  uint8_t  tmpFs[MAX_LOG];   // 10.12 (22): пометка F читается из флеша

  while (f.available()) {
    String line = f.readStringUntil('\n');
    line.trim();
    if (line.length() == 0) continue;
    int sp = line.indexOf(' ');
    if (sp <= 0) continue;
    uint64_t us = strtoull(line.c_str(), nullptr, 10);
    if (us == 0) continue;
    // 10.12 (22): строка фальстарта — "<мкс> F <время>"; старые строки
    // без пометки читаются как финиши.
    uint8_t fsMark = 0;
    if (line[sp + 1] == 'F' &&
        (sp + 2 >= (int)line.length() || line[sp + 2] == ' ')) fsMark = 1;
    for (int i = MAX_LOG - 1; i > 0; i--) {
      tmp[i]   = tmp[i - 1];
      tmpFs[i] = tmpFs[i - 1];
    }
    tmp[0] = us;
    tmpFs[0] = fsMark;
    total = min(total + 1, MAX_LOG);
  }
  f.close();

  for (int i = 0; i < total; i++) { logTods[i] = tmp[i]; logFs[i] = tmpFs[i]; }
  logCount = total;
  Serial.print("Zhurnal iz flesh: ");
  Serial.println(total);
}

//--------------------------------------------------------------------------------------
// 10.12 (12): подставляем сохранённые номера экипажей в журнал по времени засечки.
//--------------------------------------------------------------------------------------
void loadCrewsFromFlash()
{
  if (!fsOk) return;
  File f = LittleFS.open(CREWS_PATH, "r");
  if (!f) return;

  int matched = 0;
  while (f.available()) {
    String line = f.readStringUntil('\n');
    line.trim();
    if (line.length() == 0) continue;
    int sp = line.indexOf(' ');
    if (sp < 0) continue;
    uint64_t us = strtoull(line.c_str(), nullptr, 10);
    if (us == 0) continue;
    String cr = line.substring(sp + 1);
    cr.trim();
    if (cr.length() == 0) continue;
    for (int i = 0; i < logCount; i++) {
      if (logTods[i] == us) { logCrew[i] = cr; matched++; break; }
    }
  }
  f.close();
  Serial.print("Ekipazhi iz flesh: ");
  Serial.println(matched);
}

//--------------------------------------------------------------------------------------
// 10.12 (12): сохраняем номер экипажа в /crews.log. Файл переписываем целиком
// (записей немного): строка с этим временем заменяется, пустой номер удаляет её.
// Мьютекс тот же, что у журнала — облако читает файлы без конфликтов.
//--------------------------------------------------------------------------------------
void saveCrewToFlash(uint64_t tUs, const String& crew)
{
  if (!fsOk) return;
  bool got = !logMutex || xSemaphoreTake(logMutex, pdMS_TO_TICKS(500));
  if (!got) { Serial.println("Crew: mutex busy"); return; }

  String body;
  if (crew.length() > 0)
    body += String((unsigned long long)tUs) + " " + crew + "\r\n";

  File f = LittleFS.open(CREWS_PATH, "r");
  if (f) {
    while (f.available()) {
      String line = f.readStringUntil('\n');
      line.trim();
      if (line.length() == 0) continue;
      int sp = line.indexOf(' ');
      if (sp < 0) continue;
      uint64_t us = strtoull(line.c_str(), nullptr, 10);
      if (us == tUs) continue;              // старое значение заменяется новым
      body += line + "\r\n";
    }
    f.close();
  }

  LittleFS.remove(CREWS_PATH);
  File w = LittleFS.open(CREWS_PATH, "w");
  if (w) {
    w.print(body);
    w.close();
  } else {
    Serial.println("Crew: zapis ne udalos");
  }
  if (logMutex) xSemaphoreGive(logMutex);
}

//--------------------------------------------------------------------------------------
// Запись финиша во флеш. Мьютекс — чтобы фоновая отправка не читала файл
// в момент записи. Флеш-операция короткая, мьютекс держим секунды.
//--------------------------------------------------------------------------------------
void logWriteFlash(uint64_t tUs, uint8_t fs)
{
  if (!fsOk) return;
  bool got = !logMutex || xSemaphoreTake(logMutex, pdMS_TO_TICKS(500));
  if (!got) { Serial.println("Flash: mutex busy"); return; }
  File f = LittleFS.open(LOG_PATH, "a");
  if (f) {
    f.print(String((unsigned long long)tUs));
    // 10.12 (22): фальстарт пишется строкой "<мкс> F <время>"
    f.print(fs ? " F " : " ");
    f.println(todString(tUs));
    f.close();
  } else {
    Serial.println("Flash: zapiskoy ne udalos");
  }
  if (logMutex) xSemaphoreGive(logMutex);
}

//======================================================================================
// ОБЛАКО: отправка журнала на Яндекс Диск через REST API.
// Выполняется в ОТДЕЛЬНОЙ задаче на ядре 0. Основной цикл не блокируется.
//======================================================================================

//--------------------------------------------------------------------------------------
// Журнал флеша -> CSV в памяти (до отправки). Мьютекс держим только на время чтения,
// сеть во время мьютекса не занята — блокировки основного цикла не будет.
// 10.12 (12): третья колонка CSV — номер экипажа из /crews.log.
//--------------------------------------------------------------------------------------
bool buildCsv(String &csv, int &lines)
{
  csv = "";
  lines = 0;
  if (logMutex && xSemaphoreTake(logMutex, pdMS_TO_TICKS(500)) != pdTRUE) return false;

  bool ok = false;
  File f = LittleFS.open(LOG_PATH, "r");
  if (f && f.size() > 0) {
    // ---- экипажи: читаем под тем же мьютексом, поиск по точному времени ----
    const int MAX_CR = 256;
    static uint64_t crUs[MAX_CR];
    static String   crName[MAX_CR];
    int crCnt = 0;
    File cf = LittleFS.open(CREWS_PATH, "r");
    if (cf) {
      while (cf.available() && crCnt < MAX_CR) {
        String cl = cf.readStringUntil('\n');
        cl.trim();
        if (cl.length() == 0) continue;
        int csp = cl.indexOf(' ');
        if (csp < 0) continue;
        uint64_t us = strtoull(cl.c_str(), nullptr, 10);
        if (us == 0) continue;
        crUs[crCnt] = us;
        crName[crCnt] = cl.substring(csp + 1);
        crCnt++;
      }
      cf.close();
    }

    int n = 0;
    String body;
    body.reserve(f.size() + 64);
    while (f.available()) {
      String line = f.readStringUntil('\n');
      line.trim();
      if (line.length() == 0) continue;
      int sp = line.indexOf(' ');
      if (sp < 0) continue;
      // 10.12 (22): строки фальстартов ("<мкс> F <время>") в облако не идут
      if (line[sp + 1] == 'F' &&
          (sp + 2 >= (int)line.length() || line[sp + 2] == ' ')) continue;
      n++;
      body += String(n) + " — " + line.substring(sp + 1);
      // ---- колонка "Экипаж" ----
      uint64_t us = strtoull(line.c_str(), nullptr, 10);
      for (int i = 0; i < crCnt; i++) {
        if (crUs[i] == us) {
          if (crName[i].length() > 0) body += " — " + crName[i];
          break;
        }
      }
      body += "\r\n";
    }
    f.close();
    if (n > 0) {
      // BOM — чтобы Excel понял UTF-8; заголовок по-русски в UTF-8:
      // "№ — Время — Экипаж"
      csv = "\xEF\xBB\xBF\xE2\x84\x96 \xE2\x80\x94 \xD0\x92\xD1\x80\xD0\xB5\xD0\xBC\xD1\x8F"
            " \xE2\x80\x94 \xD0\xAD\xD0\xBA\xD0\xB8\xD0\xBF\xD0\xB0\xD0\xB6\r\n" + body;
      lines = n;
      ok = true;
    }
  } else if (f) {
    f.close();
  }

  if (logMutex) xSemaphoreGive(logMutex);
  return ok;
}

//--------------------------------------------------------------------------------------
// Читаем HTTP-ответ целиком (до закрытия соединения или лимита 4 КБ).
//--------------------------------------------------------------------------------------
String cloudReadAll(WiFiClientSecure &cl)
{
  String resp;
  resp.reserve(1024);
  unsigned long t0 = millis();
  while (cl.connected() && millis() - t0 < 9000 && resp.length() < 4000) {
    while (cl.available()) {
      resp += (char)cl.read();
      if (resp.length() >= 4000) break;
    }
    if (resp.length() >= 4000) break;
    delay(5);
  }
  return resp;
}

int httpCodeFrom(const String& resp)
{
  if (!resp.startsWith("HTTP/")) return 0;
  int sp = resp.indexOf(' ');
  return resp.substring(sp + 1, sp + 4).toInt();
}

//--------------------------------------------------------------------------------------
// Диагностическое соединение: DNS -> TCP 443 -> TLS. Обычный connect() не показывает,
// ГДЕ оборвалось соединение; здесь статус на странице называет точный шаг.
// TCP пробуем дважды с паузой — случайный сбой отрабатывает сам.
//--------------------------------------------------------------------------------------
bool cloudConnect(WiFiClientSecure &cl, const char* host, const char* label)
{
  IPAddress ip;
  if (!WiFi.hostByName(host, ip)) {
    snprintf(syncStatus, sizeof(syncStatus), "%s: DNS не разрешил имя", label);
    Serial.printf("Cloud: %s DNS ne razreshil imya: %s\n", label, host);
    return false;
  }
  Serial.printf("Cloud: %s IP: %s\n", label, ip.toString().c_str());

  for (int tryNo = 1; tryNo <= 2; tryNo++) {
    WiFiClient tcp;
    bool tcpOk = tcp.connect(ip, 443);
    tcp.stop();
    if (!tcpOk) {
      snprintf(syncStatus, sizeof(syncStatus), "%s: TCP 443 ne prohodit (popytka %d)", label, tryNo);
      Serial.printf("Cloud: %s TCP 443 fail, popytka %d\n", label, tryNo);
      if (tryNo == 1) delay(1500);
      continue;
    }
    if (cl.connect(host, 443)) {
      Serial.printf("Cloud: %s TLS ok\n", label);
      return true;
    }
    snprintf(syncStatus, sizeof(syncStatus), "%s: TLS ne proshlo (heap %u, popytka %d)",
             label, (unsigned)ESP.getFreeHeap(), tryNo);
    Serial.printf("Cloud: %s TLS fail, popytka %d\n", label, tryNo);
    if (tryNo == 1) delay(1500);
  }
  return false;
}

//--------------------------------------------------------------------------------------
// Шаг 1: GET ссылки на загрузку. Возвращает href из JSON-ответа.
//--------------------------------------------------------------------------------------
bool cloudGetLink(String &href)
{
  String reqPath = urlEncodePath(cloudPathNow());
  Serial.print("Cloud path: ");
  Serial.println(cloudPathNow());

  WiFiClientSecure cl;
  cl.setInsecure();
  cl.setTimeout(15000);

  Serial.print("Cloud: heap pered TLS: ");
  Serial.println(ESP.getFreeHeap());

  if (!cloudConnect(cl, CLOUD_API_HOST, "API")) return false;

  cl.print(String("GET /v1/disk/resources/upload?path=") + reqPath +
           "&overwrite=true HTTP/1.1\r\n"
           "Host: " + CLOUD_API_HOST + "\r\n"
           "Authorization: OAuth " + cloudTokenNow() + "\r\n"
           "Connection: close\r\n\r\n");

  String resp = cloudReadAll(cl);
  cl.stop();

  int code = httpCodeFrom(resp);
  Serial.print("Cloud link resp: ");
  Serial.println(code);

  if (code == 401) {
    snprintf(syncStatus, sizeof(syncStatus), "API: kod 401 - proverte token");
    return false;
  }
  if (code != 200) {
    setSyncStatus("API: kod %d", code);
    return false;
  }

  int hp = resp.indexOf("\"href\":\"");
  if (hp < 0) {
    snprintf(syncStatus, sizeof(syncStatus), "API: otvet bez ssylki");
    Serial.println(resp.substring(0, resp.length() > 300 ? 300 : resp.length()));
    return false;
  }
  hp += 8;
  int he = resp.indexOf("\"", hp);
  if (he < 0) return false;
  href = resp.substring(hp, he);
  href.replace("\\u0026", "&");
  href.replace("\\/", "/");
  Serial.print("Cloud href: ");
  Serial.println(href.substring(0, 80));
  return true;
}

//--------------------------------------------------------------------------------------
// Шаг 2: PUT файла на uploader-хост из ссылки.
// ССЫЛКА ЯНДЕКСА СОДЕРЖИТ ПОРТ В ИМЕНИ: uploaderXXXX.disk.yandex.net:443
// Порт отрезаем, иначе DNS ищет несуществующее имя — это была причина ошибки 0.
//--------------------------------------------------------------------------------------
int cloudPutFile(const String& href, const String& csv)
{
  String rest = href;
  rest.replace("https://", "");
  int sp = rest.indexOf('/');
  if (sp <= 0) return 0;
  String hostPort = rest.substring(0, sp);
  String path = rest.substring(sp);
  String host = hostPort;
  int cp = host.indexOf(':');
  if (cp >= 0) host = host.substring(0, cp);   // uploader...net:443 -> имя без порта
  Serial.print("Cloud uploader host: ");
  Serial.println(host);

  WiFiClientSecure cl;
  cl.setInsecure();
  cl.setTimeout(15000);

  if (!cloudConnect(cl, host.c_str(), "upload")) return 0;

  cl.print(String("PUT ") + path + " HTTP/1.1\r\n"
           "Host: " + host + "\r\n"
           "Authorization: OAuth " + cloudTokenNow() + "\r\n"
           "Content-Type: text/csv; charset=utf-8\r\n"
           "Content-Length: " + String(csv.length()) + "\r\n"
           "Connection: close\r\n\r\n");
  cl.print(csv);

  String resp = cloudReadAll(cl);
  cl.stop();

  int code = httpCodeFrom(resp);
  Serial.print("Cloud upload resp: ");
  Serial.println(code);
  if (code != 200 && code != 201 && code != 202) {
    Serial.print("Cloud upload raw: ");
    Serial.println(resp.substring(0, resp.length() > 300 ? 300 : resp.length()));
  }
  return code;
}

//--------------------------------------------------------------------------------------
// Сама отправка. Вызывается из фоновой задачи.
//--------------------------------------------------------------------------------------
void cloudSync()
{
  if (WiFi.status() != WL_CONNECTED) {
    snprintf(syncStatus, sizeof(syncStatus), "нет Wi-Fi");
    Serial.println("Cloud: net Wi-Fi");
    return;
  }
  if (cloudTokenNow().length() < 10) {
    snprintf(syncStatus, sizeof(syncStatus), "нет токена");
    return;
  }
  if (!fsOk) {
    snprintf(syncStatus, sizeof(syncStatus), "нет флеша");
    return;
  }

  String csv;
  int lines = 0;
  if (!buildCsv(csv, lines)) {
    snprintf(syncStatus, sizeof(syncStatus), "лог пуст");
    return;
  }

  uint32_t heap = ESP.getFreeHeap();
  if (heap < 55000) {
    setSyncStatus("мало памяти (heap %u)", heap);
    Serial.print("Cloud: malo pamyati, heap ");
    Serial.println(heap);
    return;
  }

  snprintf(syncStatus, sizeof(syncStatus), "соединение с API...");
  String href;
  if (!cloudGetLink(href)) {
    // статус уже выставлен внутри (DNS/TCP/TLS/код/без ссылки)
    return;
  }

  snprintf(syncStatus, sizeof(syncStatus), "загрузка файла (%d строк)...", lines);
  int code = cloudPutFile(href, csv);
  if (code == 200 || code == 201 || code == 202) {
    setSyncStatus("ок, строк: %d", lines);
    Serial.println("Cloud: otpravleno, strok: " + String(lines));
    return;
  }
  setSyncStatus("загрузка: ошибка %d", code);
  Serial.println("Cloud: oshibka zagruzki " + String(code));
}

//--------------------------------------------------------------------------------------
// Фоновая задача облака. Живёт ровно одну отправку, потом самоудаление.
// Если зависла в сетевом вызове — основной цикл снимет её сторожем.
//--------------------------------------------------------------------------------------
void syncTaskFn(void*)
{
  cloudSync();
  syncTaskHandle = nullptr;
  vTaskDelete(NULL);
}

void startSyncTask()
{
  if (syncTaskHandle) {
    snprintf(syncStatus, sizeof(syncStatus), "идёт отправка...");
    return;
  }
  syncStartMs = millis();
  snprintf(syncStatus, sizeof(syncStatus), "идёт отправка...");
  if (xTaskCreatePinnedToCore(syncTaskFn, "cloud", 16384, NULL, 1,
                              (TaskHandle_t*)&syncTaskHandle, 0) != pdPASS) {
    syncTaskHandle = nullptr;
    snprintf(syncStatus, sizeof(syncStatus), "не хватило памяти на задачу");
  }
}

// Manual SYNC NTP. Set the RTC on the estimated upstream boundary, then
// verify both its calendar and its next physical transition.
void ntpSync()
{
  if (!rtcOk) { ntpMsg = "RTC не найден"; return; }
  if (WiFi.status() != WL_CONNECTED) {
    ntpMsg = "нет Wi-Fi — подключитесь к сети";
    return;
  }
  IPAddress serverIp;
  if (!WiFi.hostByName(NTP_SERVER, serverIp)) {
    ntpMsg = "не найден адрес " + String(NTP_SERVER);
    return;
  }
  WiFiUDP client;
  if (!client.begin(0)) { ntpMsg = "NTP: UDP не запущен"; return; }
  uint32_t bestRtt = 0xFFFFFFFFUL;
  uint64_t bestEpoch = 0;
  int64_t bestAt = 0;
  for (int attempt = 0; attempt < 3; ++attempt) {
    uint8_t req[48] = {};
    req[0] = 0x23;
    req[40] = 0xE0; req[41] = 0x01; req[42] = 0x00; req[43] = 0x01;
    uint32_t token = (uint32_t)esp_timer_get_time();
    req[44] = token >> 24; req[45] = token >> 16;
    req[46] = token >> 8; req[47] = token;
    if (!client.beginPacket(serverIp, 123)) continue;
    client.write(req, sizeof(req));
    int64_t sent = esp_timer_get_time();
    if (!client.endPacket()) continue;
    while (esp_timer_get_time() - sent < 2000000) {
      int length = client.parsePacket();
      if (length >= 48) {
        uint8_t reply[48];
        int n = client.read(reply, sizeof(reply));
        int64_t received = esp_timer_get_time();
        uint32_t rtt = (uint32_t)(received - sent);
        if (n == 48 && client.remoteIP() == serverIp && client.remotePort() == 123 &&
            (reply[0] & 7) == 4 && (reply[0] >> 6) != 3 &&
            reply[1] >= 1 && reply[1] <= 15 &&
            memcmp(reply + 24, req + 40, 8) == 0) {
          uint32_t sec = ((uint32_t)reply[40] << 24) | ((uint32_t)reply[41] << 16) |
                         ((uint32_t)reply[42] << 8) | reply[43];
          uint32_t frac = ((uint32_t)reply[44] << 24) | ((uint32_t)reply[45] << 16) |
                          ((uint32_t)reply[46] << 8) | reply[47];
          uint32_t unixSec = sec - 2208988800UL;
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
  if (!bestEpoch) { ntpMsg = "NTP не ответил"; return; }
  Serial.printf("NTP: RTT=%lu us\n", (unsigned long)bestRtt);

  bool wasTrusted = p10Trusted;
  if (!p10SetReady(false)) { ntpMsg = "NVS write FAIL"; return; }
  p10Trusted = false;
  uint64_t now = bestEpoch + (uint64_t)(esp_timer_get_time() - bestAt);
  uint64_t target = (now / 1000000ULL + 1) * 1000000ULL;
  int64_t deadline = bestAt + (int64_t)(target - bestEpoch);
  while (esp_timer_get_time() < deadline) {
    int64_t left = deadline - esp_timer_get_time();
    if (left > 2000) delay(1);
    else if (left > 0) delayMicroseconds((uint32_t)(left > 100 ? 100 : left));
  }
  if (esp_timer_get_time() - deadline > 10000) {
    p10Trusted = wasTrusted && p10SetReady(true);
    ntpMsg = "NTP: пропущена граница секунды";
    return;
  }
  // The upstream master encodes its local time in the NTP seconds field.
  uint32_t targetSec = (uint32_t)(target / 1000000ULL);
  rtc.adjust(DateTime(targetSec));
  p10ResetCapture();
  DateTime check = rtc.now(), edge;
  bool ok = p10ValidCalendar(check) && check.unixtime() == targetSec &&
            !rtc.lostPower() && p10WaitEdge(edge);
  if (ok) {
    int64_t error = p10AnchorUs - (deadline + 1000000LL);
    Serial.printf("RTC edge vs NTP boundary: %lld us\n", (long long)error);
    if (error < -50000 || error > 50000) ok = false;
  }
  if (ok) ok = p10SetReady(true);
  p10Trusted = ok;
  if (!ok) { ntpMsg = "RTC check FAIL — повторите SYNC"; return; }
  p10MirrorSystem(edge, 0);
  DateTime local((uint32_t)((int64_t)targetSec + (int64_t)tzHours * 3600));
  char result[32];
  snprintf(result, sizeof(result), "NTP OK %02u:%02u (%.1f ms)",
           local.hour(), local.minute(), bestRtt / 1000.0);
  ntpMsg = result;
  Serial.println("NTP Sync OK; DS3231 primary");
}


//--------------------------------------------------------------------------------------
// Цифры отсчёта 8x12
//--------------------------------------------------------------------------------------
const byte DIGITS[10][12] = {
  { 0x7E,0x7E,0xC3,0xC3,0xC3,0xC3,0xC3,0xC3,0xC3,0xC3,0x7E,0x7E }, // 0
  { 0x03,0x03,0x03,0x03,0x03,0x03,0x03,0x03,0x03,0x03,0x03,0x03 }, // 1
  { 0x7E,0x7E,0x03,0x03,0x03,0x7E,0x7E,0xC0,0xC0,0xC0,0x7E,0x7E }, // 2
  { 0x7E,0x7E,0x03,0x03,0x03,0x7E,0x7E,0x03,0x03,0x03,0x7E,0x7E }, // 3
  { 0xC3,0xC3,0xC3,0xC3,0xC3,0xFF,0xFF,0x03,0x03,0x03,0x03,0x03 }, // 4
  { 0x7E,0x7E,0xC0,0xC0,0xC0,0x7E,0x7E,0x03,0x03,0x03,0x7E,0x7E }, // 5
  { 0x7E,0x7E,0xC0,0xC0,0xC0,0x7E,0x7E,0xC3,0xC3,0xC3,0x7E,0x7E }, // 6
  { 0x7E,0x7E,0x03,0x03,0x03,0x03,0x03,0x03,0x03,0x03,0x03,0x03 }, // 7
  { 0x7E,0x7E,0xC3,0xC3,0xC3,0x7E,0x7E,0xC3,0xC3,0xC3,0x7E,0x7E }, // 8
  { 0x7E,0x7E,0xC3,0xC3,0xC3,0x7E,0x7E,0x03,0x03,0x03,0x7E,0x7E }  // 9
};

void drawSegDigit(int x, int y, int n)
{
  const byte* rows = DIGITS[n];
  for (int r = 0; r < 12; r++)
    for (int c = 0; c < 8; c++)
      if (rows[r] & (0x80 >> c))
        dmd.writePixel(x + c, y + r, GRAPHICS_NORMAL, true);
}

const uint16_t GLYPH_F[14] = {
  0xFFF0, 0xFFF0, 0xE000, 0xE000, 0xE000, 0xE000, 0xFFE0, 0xFFE0,
  0xE000, 0xE000, 0xE000, 0xE000, 0xE000, 0xE000
};
const uint16_t GLYPH_S[14] = {
  0x7FE0, 0xFFF0, 0xC030, 0xC000, 0xC000, 0xC000, 0xFFE0, 0x0070,
  0x0030, 0x0030, 0x0030, 0xC030, 0x7FE0, 0x1F80
};

void drawGlyph12(int x, int y, const uint16_t* g)
{
  for (int r = 0; r < 14; r++)
    for (int c = 0; c < 12; c++)
      if (g[r] & (0x8000 >> c))
        dmd.writePixel(x + c, y + r, GRAPHICS_NORMAL, true);
}

void showFS()
{
  dmd.clearScreen(true);
  for (int dy = 0; dy <= 16; dy += 16) {
    drawGlyph12(3,  1 + dy, GLYPH_F);
    drawGlyph12(17, 1 + dy, GLYPH_S);
  }
}

bool drawClockRow(const char* s, int gap, bool bold, int y)
{
  int w[5];
  int total = 0;
  for (int i = 0; i < 5; i++) {
    w[i] = dmd.charWidth(s[i]) + (bold ? 1 : 0);
    total += w[i];
  }
  total += 4 * gap;
  if (total > DMD_PIXELS_ACROSS) return false;

  int x = (DMD_PIXELS_ACROSS - total) / 2;
  for (int i = 0; i < 5; i++) {
    if (s[i] != ':' || lastColonOn) {
      dmd.drawChar(x, y, s[i], GRAPHICS_NORMAL);
      if (bold) dmd.drawChar(x + 1, y, s[i], GRAPHICS_NORMAL);
    }
    x += w[i] + gap;
  }
  return true;
}

void showSplash()
{
  dmd.clearScreen(true);
  const char* lines[2] = { "PERM", "XPOH" };
  const int ys[2] = { 0, 8 };
  for (int dy = 0; dy <= 16; dy += 16) {
    for (int l = 0; l < 2; l++) {
      int total = 0;
      for (int i = 0; lines[l][i]; i++) total += dmd.charWidth(lines[l][i]);
      total += 3;
      int x = (DMD_PIXELS_ACROSS - total) / 2;
      for (int i = 0; lines[l][i]; i++) {
        dmd.drawChar(x, ys[l] + dy, lines[l][i], GRAPHICS_NORMAL);
        x += dmd.charWidth(lines[l][i]) + 1;
      }
    }
  }
}

void showNoTime()
{
  dmd.clearScreen(true);
  lastColonOn = true;
  for (int dy = 0; dy <= 16; dy += 16) {
    if (!drawClockRow("--:--", 1, false, dy))
      drawClockRow("--:--", 0, false, dy);
  }
}

//--------------------------------------------------------------------------------------
// Индикация межстартового интервала: прежнее место, правый нижний угол,
// блок 2x2; при 2 мин сверху ещё четыре (14.12 (31): без изменений).
//--------------------------------------------------------------------------------------
void drawPeriodIndicator()
{
  if (clockOnly || finishMode) return;
  for (int dy = 0; dy <= 16; dy += 16) {
    dmd.writePixel(30, dy + 14, GRAPHICS_NORMAL, true);
    dmd.writePixel(31, dy + 14, GRAPHICS_NORMAL, true);
    dmd.writePixel(30, dy + 15, GRAPHICS_NORMAL, true);
    dmd.writePixel(31, dy + 15, GRAPHICS_NORMAL, true);
    if (activePeriod == 2) {
      dmd.writePixel(30, dy + 12, GRAPHICS_NORMAL, true);
      dmd.writePixel(31, dy + 12, GRAPHICS_NORMAL, true);
      dmd.writePixel(30, dy + 13, GRAPHICS_NORMAL, true);
      dmd.writePixel(31, dy + 13, GRAPHICS_NORMAL, true);
    }
  }
}

//--------------------------------------------------------------------------------------
// Часы: HH:MM — SystemFont5x7, ОДИН проход. Секунды внизу — тоже.
// (14.12 (33): индикация створа рисуется централизованно в loop(), не здесь.)
//--------------------------------------------------------------------------------------
void showClock(const struct tm & t)
{
  dmd.clearScreen(true);
  char s[5];
  s[0] = '0' + ((t.tm_hour / 10) % 10);
  s[1] = '0' + (t.tm_hour % 10);
  s[2] = ':';
  s[3] = '0' + ((t.tm_min / 10) % 10);
  s[4] = '0' + (t.tm_min % 10);
  lastColonOn = (t.tm_sec % 2 == 0);

  for (int dy = 0; dy <= 16; dy += 16) {
    if      (drawClockRow(s, 1, false, dy)) { }
    else         drawClockRow(s, 0, false, dy);
  }

  char ss[3];
  ss[0] = '0' + ((t.tm_sec / 10) % 10);
  ss[1] = '0' + (t.tm_sec % 10);
  ss[2] = '\0';

  int w0 = dmd.charWidth(ss[0]);
  int w1 = dmd.charWidth(ss[1]);
  int x  = (DMD_PIXELS_ACROSS - (w0 + 1 + w1)) / 2;

  for (int dy = 0; dy <= 16; dy += 16) {
    dmd.drawChar(x, 8 + dy, ss[0], GRAPHICS_NORMAL);
    int x2 = x + w0 + 1;
    dmd.drawChar(x2, 8 + dy, ss[1], GRAPHICS_NORMAL);
  }
  drawPeriodIndicator();
}

//--------------------------------------------------------------------------------------
// Финиш: HH:MM крупно, внизу СС.СС (сотые).
//--------------------------------------------------------------------------------------
void showFinish(uint64_t tod)
{
  uint64_t day = tod % 86400000000ULL;
  uint32_t ms = (uint32_t)(day / 1000);
  int hh = ms / 3600000, mm = (ms / 60000) % 60;
  int ss = (ms / 1000) % 60;
  int d1 = (ms / 100) % 10, d2 = (ms / 10) % 10;

  dmd.clearScreen(true);
  lastColonOn = true;

  char hm[6];
  hm[0] = '0' + (hh / 10) % 10; hm[1] = '0' + hh % 10;
  hm[2] = ':'; hm[3] = '0' + (mm / 10) % 10; hm[4] = '0' + mm % 10; hm[5] = 0;

  for (int dy = 0; dy <= 16; dy += 16) {
    if (!drawClockRow(hm, 1, false, dy))
      drawClockRow(hm, 0, false, dy);
  }

  char sd[6];
  sd[0] = '0' + (ss / 10) % 10; sd[1] = '0' + ss % 10;
  sd[2] = '.'; sd[3] = '0' + d1; sd[4] = '0' + d2; sd[5] = 0;

  int w[5];
  for (int i = 0; i < 5; i++) w[i] = dmd.charWidth(sd[i]);
  int gap = 1;
  int total = w[0] + w[1] + w[2] + w[3] + w[4] + 4 * gap;
  if (total > DMD_PIXELS_ACROSS) { gap = 0; total = w[0] + w[1] + w[2] + w[3] + w[4]; }
  int x = (DMD_PIXELS_ACROSS - total) / 2;

  for (int dy = 0; dy <= 16; dy += 16) {
    int xx = x;
    for (int i = 0; i < 5; i++) {
      dmd.drawChar(xx, 8 + dy, sd[i], GRAPHICS_NORMAL);
      xx += w[i] + gap;
    }
  }
}

void showCountdown(int n)
{
  dmd.clearScreen(true);
  int digits[2];
  int len = 0;
  if (n >= 10) digits[len++] = n / 10;
  digits[len++] = n % 10;

  const int DW = 8;
  const int GAP = 3;
  int total = len * DW + (len - 1) * GAP;
  int x = (DMD_PIXELS_ACROSS - total) / 2;

  for (int dy = 0; dy <= 16; dy += 16) {
    int xx = x;
    for (int i = 0; i < len; i++) {
      drawSegDigit(xx, 2 + dy, digits[i]);
      xx += DW + GAP;
    }
  }
  drawPeriodIndicator();
}

void showStart()
{
  dmd.clearScreen(true);
  const char* text = "START";
  int gap = 1;
  int total = 0;
  for (int i = 0; text[i]; i++) total += dmd.charWidth(text[i]);
  total += (5 - 1) * gap;
  int x = (DMD_PIXELS_ACROSS - total) / 2;
  for (int dy = 0; dy <= 16; dy += 16) {
    int xx = x;
    for (int i = 0; text[i]; i++) {
      dmd.drawChar(xx, 4 + dy, text[i], GRAPHICS_NORMAL);
      xx += dmd.charWidth(text[i]) + gap;
    }
  }
  drawPeriodIndicator();
}

void showPeriod()
{
  dmd.clearScreen(true);
  for (int dy = 0; dy <= 16; dy += 16) {
    dmd.drawChar(12, 4 + dy, 'P', GRAPHICS_NORMAL);
    dmd.drawChar(20, 4 + dy, '0' + activePeriod, GRAPHICS_NORMAL);
  }
  drawPeriodIndicator();
}

int cycleSecond(const struct tm & t, int period)
{
  return (t.tm_min % period) * 60 + t.tm_sec;
}

void requestPeriod(int p)
{
  if (p != 1 && p != 2) return;
  if (finishMode) return;

  struct tm tb;
  uint64_t unusedTod;
  if (!p10LocalTime(tb, unusedTod, false)) return;

  int cs = cycleSecond(tb, activePeriod);
  int cycleLen = activePeriod * 60;
  bool inWindow = (tb.tm_sec >= SWITCH_FROM) && (tb.tm_sec <= SWITCH_TO) &&
                  (cs >= START_SECONDS) && (cs < cycleLen - COUNT_SECONDS);
  if (!inWindow) {
    Serial.println("Switch ignored: outside window 6..29 s");
    return;
  }
  if (p != activePeriod) {
    activePeriod = p;
    switchMinMark = (p == 2) ? tb.tm_min : -1;
    Serial.print("Interval now: ");
    Serial.println(activePeriod);
  }
}

//--------------------------------------------------------------------------------------
// Веб-страница: статическая шапка — константа во флеш, остальное — стриминг.
// АВТООБНОВЛЕНИЕ: JS перезагружает страницу каждые 5 с, НО ТОЛЬКО когда курсор
// не стоит в поле ввода или на кнопке — иначе напечатанное стирается.
// 14.12 (27): заголовок окна браузера — «Часы» (слово «Табло» убрано).
//--------------------------------------------------------------------------------------
const char PAGE_HEAD[] =
  "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n\r\n"
  "<!DOCTYPE html><html><head><meta charset='utf-8'>"
  "<meta name='viewport' content='width=device-width,initial-scale=1'>"
  "<title>Часы</title><style>"
  "body{font-family:sans-serif;text-align:center;margin-top:30px}"
  "a.btn{display:inline-block;margin:8px;padding:14px 24px;font-size:18px;"
  "background:#2c6fdb;color:#fff;border-radius:10px;text-decoration:none}"
  "a.active{background:#1a9b45}"
  "a.rbt{background:#b0413e}"
  "table{margin:6px auto;border-collapse:collapse}"
  "td,th{padding:3px 14px;font-size:17px}"
  "a.clr{font-size:13px;color:#888;text-decoration:none}"
  "p.tod{font-size:22px;margin:6px}"
  "p.msg{font-size:15px;color:#555}"
  "input{font-size:18px;text-align:center}"
  "</style>"
  "<script>"
  "setInterval(function(){if(window.syncPending)return;var a=document.activeElement;"
  "if(a&&(a.tagName=='INPUT'||a.tagName=='BUTTON'))return;"
  "location.reload();},5000);"
  "</script></head><body>";

//--------------------------------------------------------------------------------------
// ГЛАВНАЯ ВКЛАДКА (Start / FINISH). 14.12 (24)-(27): всё служебное убрано —
// Wi-Fi, NTP, Time Zone, Time, Cloud (кроме FINISH) и Обновление. Сверху —
// только кнопки режимов, без заголовка. 14.12 (32): ссылка "ubrat imya" убрана.
//--------------------------------------------------------------------------------------
void sendPage(WiFiClient &client)
{
  client.print(PAGE_HEAD);

  String buf;
  buf.reserve(560);
  auto w = [&](const String &s) {
    buf += s;
    if (buf.length() >= 480) { client.print(buf); buf = ""; }
  };

  // 14.12 (23): Start активен только в цикле Start (не KB и не FINISH) —
  // иначе после включения в KB зелёными горели сразу две кнопки.
  // 14.12 (27): заголовок «Режим часов» над кнопками убран.
  w("<a class='btn"); if (!finishMode && !clockOnly) w(" active");
  w("' href='/set?f=0'>Start</a>");
  w("<a class='btn"); if (finishMode) w(" active");
  w("' href='/set?f=1'>FINISH</a>");

  if (finishMode) {
    // ---- окно спецучастка: показывается только на вкладке FINISH ----
    // 14.12 (32): ссылка "ubrat imya" убрана; сброс — запрос /setsu?su=
    w("<h2>Спецучасток</h2>");
    w("<p class='msg'>Файл на Диске: /rally-timing/" + cloudFile() + "</p>");
    if (suMsg.length()) w("<p class='msg'><b>" + suMsg + "</b></p>");
    w("<form action='/setsu' autocomplete='off'>"
      "<input name='su' value='" + suName + "' placeholder='СУ-1' size='16' "
      "autocomplete='off' autocapitalize='off' spellcheck='false'>"
      " <input type='submit' value='OK'></form>");
  }

  if (!finishMode) {
    w("<a class='btn"); if (clockOnly) w(" active");
    w("' href='/set?m=1'>KB</a>");
    // 14.12 (27): «Период» -> «Межстартовый интервал»
    w("<h2>Межстартовый интервал</h2>");
    w("<a class='btn"); if (activePeriod == 1) w(" active");
    w("' href='/set?p=1'>1 мин</a><br>");
    w("<a class='btn"); if (activePeriod == 2) w(" active");
    w("' href='/set?p=2'>2 мин</a>");
    w("<h2>Яркость</h2>");
    w("<a class='btn"); if (brightLevel == 0) w(" active");
    w("' href='/set?br=0'>100%</a><br>");
    w("<a class='btn"); if (brightLevel == 1) w(" active");
    w("' href='/set?br=1'>50%</a><br>");
    w("<a class='btn"); if (brightLevel == 2) w(" active");
    w("' href='/set?br=2'>Ночь</a>");
    // 14.12 (24): кнопка входа в «Настройки» (Wi-Fi, NTP, Time Zone, Time,
    // Обновление и смена пароля — за ней, под паролем).
    w("<br><a class='btn' href='/settings'>Настройки</a>");
  }

  // ---- ЖУРНАЛ (10.12 (11)): Start — только фальстарты, FINISH — только финиши.
  // 10.12 (22): фальстарты хранятся во флеше и восстанавливаются после
  // перезагрузки; в облако не отправляются. ----
  // ---- 10.12 (12)/(21): колонка «Экипаж» у записей на обеих вкладках. ----
  w("<h2>" + String(finishMode ? "Журнал финишей" : "Журнал фальстартов") + "</h2>");
  if (finishMode)
    w("<p class='msg'>Впишите номер экипажа и нажмите OK — сохранится в журнале "
      "и попадёт в CSV на Диске. Пока не обновляйте страницу — она ждёт, "
      "пока вы печатаете.</p>");
  else
    w("<p class='msg'>Номер экипажа у фальстарта хранится во флеше. "
      "В облако фальстарты не отправляются.</p>");

  int shown = 0;
  String rows;
  // 10.12 (17): показываем журнал по порядку — самая ранняя запись сверху
  // (строка 1), новые добавляются СНИЗУ. В памяти logTods[0] — самая свежая
  // запись, поэтому идём с конца массива к началу.
  for (int i = logCount - 1; i >= 0; i--) {
    if (finishMode && logFs[i])  continue;   // FINISH: фальстарты не показываем
    if (!finishMode && !logFs[i]) continue;  // Start: финиши не показываем
    shown++;
    String crewCell = String("<td><form action='/setcrew' autocomplete='off' style='display:inline'>") +
                      "<input type='hidden' name='t' value='" +
                      String((unsigned long long)logTods[i]) + "'>" +
                      "<input name='cr' value='" + htmlEscape(logCrew[i]) +
                      "' placeholder='№' size='7' autocomplete='off' autocapitalize='off' " +
                      "spellcheck='false'> <input type='submit' value='OK'></form></td>";
    rows += "<tr><td>" + String(shown) + "</td><td>" +
            (logFs[i] ? String("<b>FS</b> ") : "") + todString(logTods[i]) +
            "</td>" + crewCell + "</tr>";
  }

  if (shown == 0) {
    w("<p class='msg'>— пусто —</p>");
  } else {
    w("<table><tr><th>#</th><th>Время</th><th>Экипаж</th></tr>" + rows + "</table><br>");
    if (fsOk) w("<a class='clr' href='/dllog'>Скачать журнал</a> ");
    w("<a class='clr' href='/clrlog'>Очистить журнал</a>");
  }

  // ---- 14.12 (25): Cloud (статус + «Отправить») — только на вкладке FINISH.
  // Автосинк работает в любом режиме независимо от кнопки. ----
  if (finishMode) {
    // ---- 10.12 (13): форма Token со страницы убрана. Токен по-прежнему
    // берётся из NVS (задать можно запросом /settoken?tk=...) либо из
    // вшитой константы. ----
    w("<h2>Cloud</h2>");
    w("<p class='msg'>Sync: " + String(syncStatus) + "</p>");
    w("<a class='btn' href='/sync'>Отправить</a>");
  }

  // ---- 14.12 (26): «Обновление» перенесено в «Настройки». Reboot остался
  // на главной вкладке (14.12 (16): с FINISH убран). ----
  if (!finishMode) {
    w("<h2>Reboot</h2>");
    w("<a class='btn rbt' href='/reboot'>REBOOT</a>");
  }

  if (buf.length()) client.print(buf);
  client.print("</body></html>");
}

//--------------------------------------------------------------------------------------
// СТРАНИЦА «НАСТРОЙКИ» (14.12 (24)): вход по паролю. За паролем — блок Time,
// Wi-Fi (router), SYNC NTP, Time Zone, «Обновление» и смена пароля.
// Сессия 10 минут, продлевается при каждом действии.
//--------------------------------------------------------------------------------------
void sendSettingsPage(WiFiClient &client)
{
  client.print(PAGE_HEAD);

  String buf;
  buf.reserve(700);
  auto w = [&](const String &s) {
    buf += s;
    if (buf.length() >= 480) { client.print(buf); buf = ""; }
  };

  bool open = settingsOpen();
  if (open) sessUntil = millis() + SESS_MS;   // продлеваем сессию при заходе

  w("<h2>Настройки</h2>");
  if (sessMsg.length())
    w("<p class='msg'><b>" + sessMsg + "</b></p>");

  if (!open) {
    // ---- экран входа ----
    w("<form action='/settings' autocomplete='off'>"
      "<input name='pw' type='password' placeholder='пароль' size='16' "
      "autocomplete='new-password'>"
      " <input type='submit' value='Войти'></form>");
    w("<p class='msg'><a class='clr' href='/'>на главную вкладку</a></p>");
  } else {
    // ---- 14.12 (25): блок Time переехал сюда со вкладки Start ----
    w("<h2>Time</h2>");
    uint64_t nowTod;
    w("<p class='tod'>Now: " +
      (todExact(nowTod) ? todString(nowTod) : String("--:--:--.--")) + "</p>");
    w("<p class='msg'>Last finish: " + lastFinish + "</p>");
    w("<p class='msg'>Mode: " +
      String(finishMode ? "FINISH" : (clockOnly ? "Start (KB)"
                                                : "Start (FS v otschete)")) + "</p>");
    w("<p class='msg'>RTC: " + p10RtcStatus() + "</p>");
    w("<p class='msg'>Flash: " + String(fsOk ? "OK" : "not found") + "</p>");

    // ---- 14.12 (33): статус створа виден в «Настройках» — для проверки пульса,
    // пока точка ещё не отлажена глазами ----
    w("<p class='msg'>Створ: " +
      String(lastGateSeen ? (gateAlive() ? "жив (пульс есть)" : "потерян (пульса нет >6 с)")
                          : "не подключён") + "</p>");

    // ---- Wi-Fi (router): переехал со вкладки Start (14.12 (24)) ----
    w("<h2>Wi-Fi (router)</h2>");
    w("<p class='msg'>STA: " +
      (WiFi.status() == WL_CONNECTED
         ? String("podklucheno, IP ") + WiFi.localIP().toString()
         : String("ne podklucheno")) + "</p>");
    w("<p class='msg'>Set: " + (staSsid.length() ? staSsid : String("— net —")) + "</p>");
    if (wifiMsg.length() && wifiMsg != String("—"))
      w("<p class='msg'><b>" + wifiMsg + "</b></p>");
    w("<form action='/setwifi' autocomplete='off'>"
      "<input name='ssid' placeholder='SSID' size='16' autocomplete='off' autocapitalize='off' spellcheck='false'> "
      "<input name='pass' type='password' placeholder='parol' size='16' autocomplete='new-password'>"
      " <input type='submit' value='SAVE'></form>");
    w("<a class='clr' href='/setwifi?ssid=&pass='>otkluchit router</a>");

    // ---- 16.12 (7): ручное подключение/отключение мастер-часов ----
    w("<h2>Мастер-часы</h2>");
    if (WiFi.status() == WL_CONNECTED)
      w("<p class='msg'>STA: podklucheno, IP " + WiFi.localIP().toString() + "</p>");
    else if (masterOff)
      w("<p class='msg'>STA: otkluchen vruchnuyu — avtopodkluchenie vyklyucheno</p>");
    else
      w("<p class='msg'>STA: ne podklucheno (jdet popytki...)</p>");
    if (WiFi.status() != WL_CONNECTED)
      w("<a class='btn' href='/master?on=1'>Вкл мастер</a><br>");
    w("<a class='btn rbt' href='/master?off=1'>Выкл мастер</a>");
    w("<p class='msg'>Poryadok: VKL ***STA_SSID*** -> SYNC NTP -> VYKL ***STA_SSID***. "
      "Vremya ostayotsya v RTC i rabotaet bez seti. "
      "Posle perezagruzki STA ne podnimaetsya - tolko po knopke.</p>");

    // ---- NTP: переехал со вкладки Start (14.12 (24)).
    // 16.12 (2): кнопка теперь синхронизирует С ОДНОГО нажатия — свой
    // UDP-запрос, 3 попытки, компенсация сетевой задержки, сразу в RTC. ----
    w("<h2>NTP</h2>");
    w("<p class='msg'>NTP: " + ntpMsg + "</p>");
    w("<p class='msg'>RTC: " + p10RtcStatus() + "</p>");
    w("<a class='btn' href='/ntp' onclick='window.syncPending=true;this.style.opacity=0.6;this.textContent=&quot;SYNC NTP...&quot;'>SYNC NTP</a>");

    // ---- Time Zone: переехал со вкладки Start (14.12 (24)).
    // 16.12 (1): UTC+0 — режим синхры от мастер-часов (время мастера
    // уже локальное, добавлять пояс нельзя). UTC+3/4/5 — для работы
    // напрямую от роутера/интернета. ----
    w("<h2>Timezone</h2>");
    w("<a class='btn"); if (tzHours == 0) w(" active");
    w("' href='/set?tz=0'>UTC+0 (мастер)</a><br>");
    w("<a class='btn"); if (tzHours == 3) w(" active");
    w("' href='/set?tz=3'>UTC+3</a><br>");
    w("<a class='btn"); if (tzHours == 4) w(" active");
    w("' href='/set?tz=4'>UTC+4</a><br>");
    w("<a class='btn"); if (tzHours == 5) w(" active");
    w("' href='/set?tz=5'>UTC+5</a>");

    // ---- 14.12 (26): «Обновление» переехало сюда со вкладки Start ----
    w("<h2>Обновление</h2>");
    w("<p class='msg'>Браузер: <a href='http://192.168.10.1:8080/update'>"
      "192.168.10.1:8080/update</a></p>");
    String staIpUpd = (WiFi.status() == WL_CONNECTED)
                        ? WiFi.localIP().toString() : String("—");
    w("<p class='msg'>Через роутер: " + staIpUpd + ":8080/update"
      " (логин ********, пароль ********)</p>");
    w("<p class='msg'>IDE: в списке портов появится esp32 (сеть),"
      " пароль ********</p>");

    // ---- смена пароля (работает только при открытой сессии) ----
    w("<h2>Смена пароля</h2>");
    w("<form action='/setpass' autocomplete='off'>"
      "<input name='old' type='password' placeholder='старый пароль' size='16' "
      "autocomplete='new-password'> "
      "<input name='new' type='password' placeholder='новый (мин. 4)' size='16' "
      "autocomplete='new-password'>"
      " <input type='submit' value='OK'></form>");

    w("<br><a class='btn rbt' href='/settings?out=1'>Закрыть настройки</a>");
  }

  if (buf.length()) client.print(buf);
  client.print("</body></html>");
}

void handleClientRequest()
{
  WiFiClient client = server.available();
  if (!client) return;

  String request = "";
  unsigned long t0 = millis();
  while (client.connected() && millis() - t0 < 200) {
    while (client.available()) {
      request += (char)client.read();
      if (request.indexOf("\r\n\r\n") > 0) break;
    }
    if (request.indexOf("\r\n\r\n") > 0) break;
  }

  int sp = request.indexOf(' ');
  if (sp >= 0) {
    String url = request.substring(sp + 1, request.indexOf(' ', sp + 1));

    if (url.startsWith("/reboot")) {
      client.print("HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n"
                   "Connection: close\r\n\r\n"
                   "<html><body><p>Rebooting...</p></body></html>");
      client.flush();
      delay(300);
      ESP.restart();
    }

    // ---- 14.12 (24): страница «Настройки» (вход по паролю / выход) ----
    if (url.startsWith("/settings")) {
      if (url.indexOf("out=1") >= 0) {
        sessOpen = false;
        sessMsg = "";
        client.print("HTTP/1.1 302 Found\r\nLocation: /\r\n\r\n");
        client.stop();
        return;
      }
      if (!settingsOpen()) {
        String pw = urlDecode(getUrlParam(url, "pw"));
        if (pw.length() > 0) {
          if (pw == setPass) {
            sessOpen = true;
            sessUntil = millis() + SESS_MS;
            sessMsg = "";
          } else {
            sessMsg = "неверный пароль";
          }
        }
        if (!settingsOpen()) {
          sendSettingsPage(client);
          client.stop();
          return;
        }
      }
      sendSettingsPage(client);
      client.stop();
      return;
    }

    // ---- 14.12 (24): смена пароля — только при открытой сессии ----
    if (url.startsWith("/setpass")) {
      if (!settingsOpen()) {
        client.print("HTTP/1.1 302 Found\r\nLocation: /settings\r\n\r\n");
        client.stop();
        return;
      }
      String o = urlDecode(getUrlParam(url, "old"));
      String n = urlDecode(getUrlParam(url, "new"));
      if (o == setPass && n.length() >= 4) {
        prefs.begin("rallytiming", false);
        prefs.putString("spw", n);
        prefs.end();
        setPass = n;
        sessMsg = "пароль изменён";
        Serial.println("Settings: parol izmenen");
      } else {
        sessMsg = (o != setPass)
                    ? "пароль не изменён: старый неверный"
                    : "пароль не изменён: новый короче 4 символов";
      }
      sessUntil = millis() + SESS_MS;
      client.print("HTTP/1.1 302 Found\r\nLocation: /settings\r\n\r\n");
      client.stop();
      return;
    }

    // ---- 16.12 (7): ручное подключение/отключение мастер-часов ----
    // Подключить: снимает флаг ручного отключения и поднимает STA к мастеру
    // (если в NVS нет роутера — берутся дефолтные ***STA_SSID***/********).
    // Отключить: ставит флаг в NVS — STA не поднимается ни при старте, ни
    // ретраями, пока не нажмут «Подключить». Время остаётся в RTC.
    if (url.startsWith("/master")) {
      if (!settingsOpen()) {
        client.print("HTTP/1.1 302 Found\r\nLocation: /settings\r\n\r\n");
        client.stop();
        return;
      }
      prefs.begin("rallytiming", false);
      if (url.indexOf("on=1") >= 0) {
        masterOff = false;
        staWanted = true;    // 16.12 (10): STA живёт до «Выкл мастер» или ребута
        prefs.putUInt("mastoff", 0);
        // 16.12 (9): кнопка ВСЕГДА идёт к мастер-часам — жёсткие константы
        // WIFI_SSID/WIFI_PASS, а не то, что осталось в NVS от роутера.
        // Сохранённые роутерные сети подключаются только через SAVE в форме
        // Wi-Fi (router) — эти пути больше не пересекаются.
        staSsid = WIFI_SSID;
        staPass = WIFI_PASS;
        prefs.putString("ssid", staSsid);
        prefs.putString("pass", staPass);
        WiFi.mode(WIFI_AP_STA);
        WiFi.begin(staSsid.c_str(), staPass.c_str());
        wifiMsg = "podklyuchayus k ***STA_SSID*** — jdite ~10 s, potom SYNC NTP";
        Serial.print("Master: ruchnoe podklyuchenie k ");
        Serial.println(staSsid);
      } else {
        masterOff = true;
        staWanted = false;   // 16.12 (10)
        prefs.putUInt("mastoff", 1);
        WiFi.disconnect(true, true);
        WiFi.mode(WIFI_AP);
        wifiMsg = "master otkluchen vruchnuyu — avtopodkluchenie stoit";
        Serial.println("Master: STA otkluchen vruchnuyu");
      }
      prefs.end();
      sessUntil = millis() + SESS_MS;
      client.print("HTTP/1.1 302 Found\r\nLocation: /settings\r\n\r\n");
      client.stop();
      return;
    }

    // Return to settings only after the NTP operation has finished.
    if (url.startsWith("/ntp")) {
      if (!settingsOpen()) {
        client.print("HTTP/1.1 302 Found\r\nLocation: /settings\r\n\r\n");
        client.stop();
        return;
      }
      sessUntil = millis() + SESS_MS;
      ntpSync();
      Serial.println("NTP result: " + ntpMsg);
      sessUntil = millis() + SESS_MS;
      client.print("HTTP/1.1 303 See Other\r\nLocation: /settings\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n");
      client.stop();
      return;
    }

    // ---- Wi-Fi: только при открытой сессии, редирект в «Настройки» ----
    if (url.startsWith("/setwifi")) {
      if (!settingsOpen()) {
        client.print("HTTP/1.1 302 Found\r\nLocation: /settings\r\n\r\n");
        client.stop();
        return;
      }
      String s = urlDecode(getUrlParam(url, "ssid"));
      String p = urlDecode(getUrlParam(url, "pass"));
      prefs.begin("rallytiming", false);
      if (s.length() > 0) {
        prefs.putString("ssid", s);
        prefs.putString("pass", p);
        staSsid = s;
        staPass = p;
        masterOff = false;               // 16.12 (7): SAVE = явное подключение
        prefs.putUInt("mastoff", 0);
        staWanted = true;    // 16.12 (10): SAVE = ручное подключение в этой сессии
        wifiMsg = "sohraneno, podkluchayus k " + s;
        WiFi.mode(WIFI_AP_STA);
        WiFi.begin(staSsid.c_str(), staPass.c_str());
        Serial.print("Wi-Fi STA: podkluchenie k ");
        Serial.println(staSsid);
      } else {
        // 16.12 (6): раньше prefs.clear() стирал ВЕСЬ namespace — токен облака,
        // имя спецучастка, пароль страницы и сохранённую фазу RTC. Удаляем
        // только ключи Wi-Fi.
        prefs.remove("ssid");
        prefs.remove("pass");
        staSsid = "";
        staPass = "";
        masterOff = true;                // 16.12 (7): и не переподключаться
        prefs.putUInt("mastoff", 1);
        staWanted = false;   // 16.12 (10)
        wifiMsg = "router otkluchen - tol'ko tochka ***AP_SSID***";
        WiFi.disconnect(true, true);
        WiFi.mode(WIFI_AP);
        Serial.println("Wi-Fi STA otkluchen po nastroikam");
      }
      prefs.end();
      sessUntil = millis() + SESS_MS;
      client.print("HTTP/1.1 302 Found\r\nLocation: /settings\r\n\r\n");
      client.stop();
      return;
    }

    if (url.startsWith("/settoken")) {
      // 10.12 (13): форма со страницы убрана, обработчик оставлен — токен можно
      // задать прямым запросом /settoken?tk=...
      String tk = urlDecode(getUrlParam(url, "tk"));
      prefs.begin("rallytiming", false);
      if (tk.length() > 0) {
        prefs.putString("otoken", tk);
        cloudToken = tk;
        wifiMsg = "token sohranen (primer: " + tk.substring(0, 6) + "...)";
      } else {
        prefs.remove("otoken");
        cloudToken = "";
        wifiMsg = "token ster — rabotaet vshitij";
      }
      prefs.end();
      client.print("HTTP/1.1 302 Found\r\nLocation: /\r\n\r\n");
      client.stop();
      return;
    }

    if (url.startsWith("/setsu")) {
      // ---- спецучасток: имя файла финишей на Диске ----
      String s = urlDecode(getUrlParam(url, "su"));
      s.trim();
      String clean = "";
      for (int i = 0; i < (int)s.length() && clean.length() < 24; i++) {
        char c = s[i];
        if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' ||
            c == '"' || c == '<' || c == '>' || c == '|' || c == '.') continue;
        clean += c;
      }
      prefs.begin("rallytiming", false);
      if (clean.length() > 0) {
        suName = clean;
        prefs.putString("su", suName);
        suMsg = "файл: Finish " + suName + ".csv";
        Serial.println("SU: " + suName);
      } else {
        prefs.remove("su");
        suName = "";
        suMsg = "имя убрано — файл finish.csv";
      }
      prefs.end();
      client.print("HTTP/1.1 302 Found\r\nLocation: /\r\n\r\n");
      client.stop();
      return;
    }

    // ---- 10.12 (12): сохранение номера экипажа у финиша ----
    // Запись ищется по точному времени засечки (мкс) — оно не меняется,
    // номера строк в кольцевом журнале съезжать не боятся.
    if (url.startsWith("/setcrew")) {
      String ts = getUrlParam(url, "t");
      String cr = urlDecode(getUrlParam(url, "cr"));
      cr.trim();
      String clean = "";
      for (int i = 0; i < (int)cr.length() && clean.length() < 16; i++) {
        char c = cr[i];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n' ||
            c == '"' || c == '<' || c == '>') continue;
        clean += c;
      }
      if (ts.length() > 0) {
        uint64_t us = strtoull(ts.c_str(), nullptr, 10);
        if (us > 0) {
          bool found = false;
          for (int i = 0; i < logCount; i++) {
            if (logTods[i] == us) { logCrew[i] = clean; found = true; break; }
          }
          if (found) {
            saveCrewToFlash(us, clean);
            Serial.print("Crew: ");
            Serial.print(todString(us));
            Serial.print(" -> ");
            Serial.println(clean.length() ? clean : "(ster)");
          }
        }
      }
      client.print("HTTP/1.1 302 Found\r\nLocation: /\r\n\r\n");
      client.stop();
      return;
    }

    if (url.startsWith("/time")) {
      client.print("HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n\r\n");
      uint64_t tod;
      if (todExact(tod)) client.print(String((unsigned long long)tod));
      client.stop();
      return;
    }

    if (url.startsWith("/mark")) {
      String id = getUrlParam(url, "id");

      int tp = url.indexOf("?t=");
      if (tp < 0) tp = url.indexOf("&t=");
      if (tp >= 0) {
        String tstr = url.substring(tp + 3);
        int amp = tstr.indexOf('&');
        if (amp >= 0) tstr = tstr.substring(0, amp);
        processMark(strtoull(tstr.c_str(), nullptr, 10), id);
      } else {
        uint64_t own;
        if (todExact(own)) processMark(own, id);
        else Serial.println("Mark not timed: RTC phase unavailable");
      }
      client.print("HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n\r\nOK");
      client.stop();
      return;
    }

    if (url.startsWith("/clrlog")) {
      bool got = !logMutex || xSemaphoreTake(logMutex, pdMS_TO_TICKS(500));
      if (got) {
        logCount = 0;
        lastFinish = "--:--:--.--";
        if (fsOk) {
          LittleFS.remove(LOG_PATH);
          LittleFS.remove(CREWS_PATH);   // 10.12 (12): журналы чистим вместе
        }
        if (logMutex) xSemaphoreGive(logMutex);
      }
      client.print("HTTP/1.1 302 Found\r\nLocation: /\r\n\r\n");
      client.stop();
      return;
    }

    if (url.startsWith("/sync")) {
      client.print("HTTP/1.1 302 Found\r\nLocation: /\r\n\r\n");
      client.stop();
      syncNow = true;
      return;
    }

    if (url.startsWith("/dllog") && fsOk) {
      File f = LittleFS.open(LOG_PATH, "r");
      client.print("HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n"
                   "Content-Disposition: attachment; filename=\"marks.log\"\r\n\r\n");
      if (f) {
        byte fb[256];
        while (f.available()) {
          int k = f.read(fb, sizeof(fb));
          if (k <= 0) break;
          client.write(fb, k);
        }
        f.close();
      }
      client.stop();
      return;
    }

    // ---- Start: запуск цикла СРАЗУ с интервалом 1 мин ----
    if (url.startsWith("/set?f=0")) {
      finishMode = false;
      clockOnly = false;
      activePeriod = 1;
      switchMinMark = -1;
      finishShowUntil = 0;
      fsLatched = false;
      fsNoStart = false;
    }
    if (url.startsWith("/set?f=1")) {
      finishMode = true;
      clockOnly = false;          // ФИКС: FINISH снимает KB, иначе засечки игнорировались
      fsLatched = false;
      fsNoStart = false;
    }

    if (url.startsWith("/set?m=0")) {
      clockOnly = false;
      fsLatched = false;
      fsNoStart = false;
    }
    if (url.startsWith("/set?m=1")) {
      clockOnly = true;
      finishMode = false;         // KB — только часы, без чужих режимов
      fsLatched = false;
      fsNoStart = false;
    }
    if (url.startsWith("/set?p=1")) requestPeriod(1);
    if (url.startsWith("/set?p=2")) requestPeriod(2);
    // ---- 14.12 (24): Time Zone — только при открытой сессии; редирект
    // ведёт обратно в «Настройки», а не на главную ----
    // ---- 16.12 (1): принят и 0 (мастер) ----
    if (url.startsWith("/set?tz=")) {
      int v = url.substring(8).toInt();
      if (settingsOpen()) {
        sessUntil = millis() + SESS_MS;
        if (v == 0 || v == 3 || v == 4 || v == 5) {
          if (v != tzHours) {
            tzHours = v;
            applyTimezone();
          }
        }
      }
      client.print("HTTP/1.1 302 Found\r\nLocation: /settings\r\n\r\n");
      client.stop();
      return;
    }
    if (url.startsWith("/set?br=")) {
      int v = url.substring(8).toInt();
      if (v >= 0 && v <= 2) {
        brightLevel = v;
        switch (v) {
          case 0: dmdBrightness = 255; dmdFrameM = 1; dmdFrameK = 1; break; // 100%
          case 1: dmdBrightness = 255; dmdFrameM = 2; dmdFrameK = 1; break; // 50%
          case 2: dmdBrightness = 5;  dmdFrameM = 4; dmdFrameK = 1; break; // ночь
        }
      }
    }

    // ---- v16 (10.12 (9)): ВСЕ действия /set?* отвечают редиректом на "/".
    // Иначе автообновление страницы (meta refresh каждые 5 с) перезапускало
    // последнее нажатое действие: /set?f=0 затирал fsLatched/fsNoStart — FS
    // при фальстарте держался пару секунд, после чего отсчёт продолжался.
    // /setsu /settoken /setcrew /settings /setpass сюда НЕ попадают: они
    // обрабатываются выше со своим редиректом. ----
    if (url.startsWith("/set?")) {
      client.print("HTTP/1.1 302 Found\r\nLocation: /\r\n\r\n");
      client.stop();
      return;
    }
  }

  sendPage(client);
  client.stop();
}

//--------------------------------------------------------------------------------------
// 10.12 (14): OTA — прошивка по воздуху. Два канала:
//   1) ArduinoOTA — порт из Arduino IDE (в списке портов появится "esp32-..."),
//      пароль = пароль точки доступа (********). Первую заливку после включения
//      OTA делаем по кабелю, дальше все обновления — по Wi-Fi.
//   2) Браузер: http://IP-ТАБЛО:8080/update — форма выбора .bin,
//      логин ******** / пароль ********. Работает и через AP ***AP_SSID***, и через роутер.
// Во время заливки основной цикл замирает: экран, UDP и веб на время не работают.
// LittleFS и NVS при OTA-заливке НЕ стираются (журнал, экипажи, настройки живут).
// ВАЖНО: сама эта прошивка обязана остаться во всех следующих версиях,
// иначе OTA отключится и вернётся кабель.
//--------------------------------------------------------------------------------------
void otaBegin()
{
  ArduinoOTA.setHostname(AP_SSID);        // в сети видно как ***AP_SSID*** / ***AP2_SSID*** / ***AP3_SSID***
  ArduinoOTA.setPassword("********");  // пароль как у точки доступа
  ArduinoOTA.onStart([]() {
    Serial.println("OTA: nachalo zalivki");
  });
  ArduinoOTA.onEnd([]() {
    Serial.println("OTA: zaversheno, perezagruzka");
  });
  ArduinoOTA.onProgress([](unsigned int pos, unsigned int total) {
    static unsigned int lastPct = 0;
    unsigned int pct = (pos * 100) / total;
    if (pct != lastPct) {
      lastPct = pct;
      Serial.printf("OTA: %u%%\n", pct);
    }
  });
  ArduinoOTA.onError([](ota_error_t e) {
    Serial.print("OTA: oshibka ");
    Serial.println(e);
  });
  ArduinoOTA.begin();

  // логин и пароль для браузерной заливки
  httpUpdater.setup(&updServer, "/update", "********", "********");
  updServer.begin();
  Serial.println("OTA: IDE i browser /update (port 8080) gotovy");
}

void setup(void)
{
  Serial.begin(115200);

  pinMode(PIN_OTHER_SPI_nCS, OUTPUT);
  digitalWrite(PIN_OTHER_SPI_nCS, HIGH);
  pinMode(BTN_PIN, INPUT_PULLUP);

#if defined(ESP_ARDUINO_VERSION_MAJOR) && (ESP_ARDUINO_VERSION_MAJOR >= 3)
  timer = timerBegin(1000000);
  timerAttachInterrupt(timer, &triggerScan);
  timerAlarm(timer, 1000, true, 0);
#else
  uint8_t cpuClock = ESP.getCpuFreqMHz();
  timer = timerBegin(0, cpuClock, true);
  timerAttachInterrupt(timer, &triggerScan, true);
  timerAlarmWrite(timer, 1000, true);
  timerAlarmEnable(timer);
#endif

  dmd.clearScreen(true);
  dmd.selectFont(SystemFont5x7);
  showSplash();
  splashUntil = millis() + 10000;

  logMutex = xSemaphoreCreateMutex();

  Wire.begin(PIN_SDA, PIN_SCL);
  rtcOk = rtc.begin();
  if (!rtcOk) Serial.println("RTC not found; clock unavailable");

  fsOk = LittleFS.begin(false);  // Preserve logs if mounting fails.
  Serial.println(fsOk ? "LittleFS: OK" : "LittleFS: ERROR");
  loadLogFromFlash();
  loadCrewsFromFlash();   // 10.12 (12): номера экипажей возвращаем к финишам

  prefs.begin("rallytiming", true);
  if (prefs.isKey("otoken")) cloudToken = prefs.getString("otoken");
  if (cloudToken.length()) Serial.println("Cloud token iz NVS");
  if (prefs.isKey("su")) {
    suName = prefs.getString("su");
    Serial.println("SU iz NVS: " + suName);
  }
  if (prefs.isKey("ssid")) {
    staSsid = prefs.getString("ssid");
    staPass = prefs.getString("pass");
    Serial.println("Wi-Fi nastroika iz NVS: " + staSsid);
  } else {
    staSsid = WIFI_SSID;
    staPass = WIFI_PASS;
    Serial.println("Wi-Fi nastroiki net - defolt: " + staSsid);
  }
  // ---- 14.12 (24): пароль страницы «Настройки» из NVS или дефолт ----
  if (prefs.isKey("spw")) {
    setPass = prefs.getString("spw");
    Serial.println("Settings parol iz NVS");
  } else {
    setPass = SET_PASS_DEFAULT;
  }
  // 16.12 (7): флаг ручного отключения мастера из NVS
  masterOff = prefs.isKey("mastoff") && prefs.getUInt("mastoff", 0) == 1;
  if (masterOff) Serial.println("Master: STA otkluchen vruchnuyu (iz NVS)");

  // Preserve a valid RTC when upgrading from a sketch without this key.
  bool rtcHasReadyKey = prefs.isKey("rtcReady2");
  bool rtcReadyFromNvs = prefs.getBool("rtcReady2", false);
  prefs.end();

  p10StartClock(rtcReadyFromNvs, rtcHasReadyKey);

  // 16.12 (10): при старте — только точка доступа, STA не поднимаем
  WiFi.mode(WIFI_AP);
  WiFi.softAPConfig(AP_LOCAL_IP, AP_LOCAL_IP, IPAddress(255, 255, 255, 0));
  WiFi.softAP(AP_SSID, AP_PASS);
  WiFi.setTxPower(WIFI_POWER_11dBm);
  WiFi.setSleep(false);
  Serial.print("AP zapushchen, IP: ");
  Serial.println(WiFi.softAPIP());

  applyTimezone();

  // ---- 16.12 (10): ПОСЛЕ ПЕРЕЗАГРУЗКИ НИКАКУЮ СЕТЬ НЕ ПОДНИМАЕМ. ----
  // Табло — точка ***AP_SSID***, створ подключается к ней сам. STA поднимается
  // только вручную в текущей сессии: «Вкл мастер» или SAVE в форме
  // Wi-Fi (router). Время после включения — из RTC с сохранённой фазой.
  Serial.println("Start: tolko AP (Clock), STA ne podnimaetsya - vremya ot RTC");

udp.begin(MARK_UDP_PORT);
  server.begin();
  Serial.println("Web-server zapushchen");

  otaBegin();   // 10.12 (14): OTA из IDE и из браузера

  Serial.printf("Last reset reason: %d\n", esp_reset_reason());
}

void loop(void)
{
  // ---- 10.12 (14): OTA — обработка заливки из IDE и из браузера ----
  ArduinoOTA.handle();
  updServer.handleClient();

  // ---- UDP: мгновенный приём засечек и пульса створа ----
  int ps = udp.parsePacket();
  if (ps > 0) {
    char buf[80];
    int n = udp.read(buf, sizeof(buf) - 1);
    buf[n] = 0;
    // ---- 14.12 (28): пульс створа "HB ..." — живой, засечкой НЕ является ----
    if (buf[0] == 'H' && buf[1] == 'B') {
      lastGateSeen = millis();
    }
    else if (buf[0] == 'M' && buf[1] == ' ') {
      const char* p = buf + 2;
      while (*p == ' ') p++;
      const char* sp = strchr(p, ' ');
      if (sp) {
        String id = String(p).substring(0, sp - p);
        uint64_t t;
        if (sp[1] == '-') {
          if (todExact(t)) processMark(t, id);
          else Serial.println("Mark not timed: RTC phase unavailable");
        } else {
          processMark(strtoull(sp + 1, nullptr, 10), id);
        }
      }
    }
  }

  // ---- облако: запуск фоновой задачи ----
  if (syncNow) {
    syncNow = false;
    startSyncTask();
  }
  if (logCount > 0 && WiFi.status() == WL_CONNECTED &&
      millis() - lastMarkMs > 10000 && millis() - lastSyncTryMs > 60000 &&
      !syncTaskHandle) {
    startSyncTask();
    if (syncTaskHandle) lastSyncTryMs = millis();
  }

  // ---- сторож фоновой задачи: зависла дольше 50 с — снимаем принудительно ----
  if (syncTaskHandle && millis() - syncStartMs > SYNC_TASK_LIMIT) {
    vTaskDelete((TaskHandle_t)syncTaskHandle);
    syncTaskHandle = nullptr;
    snprintf(syncStatus, sizeof(syncStatus), "зависло при отправке — отменено");
    lastSyncTryMs = millis();
    Serial.println("Cloud: zadacha visla - snimlena storozhem");
  }

  // ---- кнопка: toggle интервала ----
  static bool btnWasPressed = false;
  static unsigned long lastBtnMs = 0;

  bool pressed = (digitalRead(BTN_PIN) == LOW);
  if (pressed && !btnWasPressed && millis() - lastBtnMs > 300) {
    if (!clockOnly && !finishMode && millis() >= splashUntil) {
      requestPeriod(activePeriod == 1 ? 2 : 1);
      lastBtnMs = millis();
      showPeriod();
      delay(1000);
    }
  }
  btnWasPressed = pressed;

  if (WiFi.status() == WL_CONNECTED || WiFi.softAPgetStationNum() > 0)
    handleClientRequest();

  static unsigned long lastWifiTry = 0;

  // 16.12 (5): повтор Wi-Fi — ТОЛЬКО когда створ молчит. Попытка STA сканирует
  // эфир, точка ***AP_SSID*** прыгает по каналам вслед за STA, и лазерный створ
  // теряет пакеты — отсюда была беспрерывная отсечка. Пока створ жив
  // (пульс или засечка свежее 6 с), STA не трогаем вовсе. Когда створ молчит
  // (нет пульса — створ выключен или потерян) — ретрай каждые 15 с.
  // 16.12 (7): при ручном отключении (кнопка «Отключить») ретраев нет вообще.
  bool gateQuiet = !gateAlive();
  // 16.12 (10): staWanted — после перезагрузки ничего не поднимаем само;
  // сеть появляется только по «Вкл мастер» / SAVE в этой сессии.
  if (staWanted && staSsid.length() > 0 && !masterOff && WiFi.status() != WL_CONNECTED && gateQuiet &&
      millis() - lastWifiTry > 15000) {
    lastWifiTry = millis();
    if (WiFi.getMode() != WIFI_AP_STA) WiFi.mode(WIFI_AP_STA);
    WiFi.begin(staSsid.c_str(), staPass.c_str());
    Serial.println("Retry Wi-Fi (stvor molchit - mozhno)");
  }

  static int lastSec = -1;
  static bool noTimeShown = false;

  struct tm t;
  if (!p10DisplayTime(t)) {
    if (millis() >= splashUntil && !noTimeShown) {
      splashUntil = 0;
      showNoTime();
      noTimeShown = true;
    }
    drawGateIndicator();   // 14.12 (33): и без времени — точка живёт
    return;
  }

  noTimeShown = false;
  int displaySecond = t.tm_hour * 3600 + t.tm_min * 60 + t.tm_sec;
  if (displaySecond != lastSec) {
    lastSec = displaySecond;

    if (millis() < splashUntil) {
      drawGateIndicator();   // 14.12 (33): и на заставке
      return;
    }
    splashUntil = 0;

    if (millis() < finishShowUntil) {
      drawGateIndicator();   // 14.12 (33): и на показе финиша
      return;
    }

    int cs = cycleSecond(t, activePeriod);
    int cycleLen = activePeriod * 60;

    bool inCountdown = (cs >= cycleLen - COUNT_SECONDS);
    if (!inCountdown) fsLatched = false;
    if (cs >= START_SECONDS && cs < cycleLen - COUNT_SECONDS) fsNoStart = false;

    if (clockOnly || finishMode) {
      showClock(t);
    } else if (fsLatched && inCountdown) {
      showFS();
    } else if (fsNoStart && cs < START_SECONDS) {
      showClock(t);
    } else if (activePeriod == 2 && t.tm_min == switchMinMark) {
      showClock(t);
    } else if (cs < START_SECONDS) {
      showStart();
    } else if (cs < cycleLen - COUNT_SECONDS) {
      showClock(t);
    } else {
      showCountdown(cycleLen - cs);
    }
  }

  // ---- 14.12 (33): индикация створа — В КАЖДОМ проходе loop(), поверх любого
  // кадра: часы KB, START, отсчёт, FS, показ финиша, заставка, "--:--".
  // Появляется сразу при первом пульсе, гаснет сразу по таймауту 6 с. ----
  drawGateIndicator();
}

// Embedded DMD32 implementation
static inline void fastPinWrite(uint8_t pin, bool val);
/*--------------------------------------------------------------------------------------

 DMD32.cpp - Function and support library for the Freetronics DMD, a 512 LED matrix display
           panel arranged in a 32 x 16 layout.

 Fork of the original DMD library, modified to work on ESP32 (Khudhur Alfarhan).
 Adapted for ESP32-S3: SPI removed, DATA/CLK driven via GPIO registers (bit-bang).
 Byte order preserved from the original Freetronics DMD library:
   in each group of 4 bytes: row3, row2, row1, then row0; MSB first.

 ИЗМЕНЕНИЯ ЭТОЙ ВЕРСИИ (важно для работы вместе с Wi-Fi / точкой доступа):
   - scanDisplayBySPI() выполняется в IRAM; внутри ISR НЕТ вызовов функций
     из flash (digitalRead/digitalWrite удалены) — иначе при активности
     Wi-Fi кэш инструкций отключается, ISR зависает и ловится interrupt
     watchdog -> перезагрузка платы;
   - nOE / A / B / SCLK переключаются прямыми записями в регистры GPIO
     (fastPinWrite), пины >32 поддерживаются через out1_w1ts/out1_w1tc;
   - ПОЛЯРНОСТЬ OE: в данной сборке OE активен по HIGH — HIGH светит
     строку, LOW гасит (в стандартной библиотеке наоборот);
   - пиксель включён при бите 0 (RAM инвертирована): «пустой» кадр
     бланка — 0xFF, а не 0x00;
   - ОСНОВНОЕ ДИММИРОВАНИЕ — БЛАНКОМ КАДРОВ (dmdFrameM/dmdFrameK из скетча):
     бланковый кадр выгружает «пустую» строку (0xFF), но OE не открывает,
     поэтому ISR короткий в ЛЮБОМ режиме (~150 мкс из слота 1000 мкс).
     Пауза в скане (dmdBrightness) — только резервная плавная подстройка,
     жёстко ограничена потолком 300 мкс и НЕ выполняется в бланковых кадрах, чтобы ISR всегда укладывался
     в бюджет таймера (раньше при dmdBrightness=0 пауза была ~750 мкс —
     это выедало CPU и вызывало перезагрузки при активности Wi-Fi);
   - АНТИ-ФАНТОМЫ: удлинены паузы стабилизации строки — 15 мкс после гашения
     OE и 30 мкс после смены строки, до открытия OE. Светодиоды полностью
     разряжаются до переключения, след соседней строки не виден;
   - бланк кадров: КАДР = 4 ВЫЗОВА скана (4 группы строк). Счётчик кадров
     увеличивается только когда bDMDByte заворачивается на 0 — иначе
     гасились бы 3 из 4 групп строк (горизонтальные прорези на экране);
   - замедленные фронты CLK против звона в проводах (паузы в shiftOutByte).

 This program is free software: you can redistribute it and/or modify it under the terms
 of the version 3 GNU General Public License as published by the Free Software Foundation.

--------------------------------------------------------------------------------------*/



extern volatile byte dmdBrightness;   // резервная плавная подстройка (255 = выкл)
extern volatile byte dmdFrameM;       // бланк кадров: период M (1 — выключен)
extern volatile byte dmdFrameK;       // бланк кадров: сколько кадров из M горят

/*--------------------------------------------------------------------------------------
 Быстрая IRAM-safe запись пина напрямую в регистры GPIO.
 Пины 0..31 — GPIO.out_w1ts / out_w1tc; пины 32 и выше — GPIO.out1_w1ts.val / out1_w1tc.val.
--------------------------------------------------------------------------------------*/
static inline void IRAM_ATTR fastPinWrite(uint8_t pin, bool val)
{
    if (pin < 32) {
        if (val) GPIO.out_w1ts = (1UL << pin);
        else     GPIO.out_w1tc = (1UL << pin);
    } else {
        if (val) GPIO.out1_w1ts.val = (1UL << (pin - 32));
        else     GPIO.out1_w1tc.val = (1UL << (pin - 32));
    }
}

/*--------------------------------------------------------------------------------------
 Setup and instantiation of DMD library
--------------------------------------------------------------------------------------*/
DMD::DMD(byte panelsWide, byte panelsHigh)
{
    DisplaysWide=panelsWide;
    DisplaysHigh=panelsHigh;
    DisplaysTotal=DisplaysWide*DisplaysHigh;
    row1 = DisplaysTotal<<4;
    row2 = DisplaysTotal<<5;
    row3 = ((DisplaysTotal<<2)*3)<<2;
    bDMDScreenRAM = (byte *) malloc(DisplaysTotal*DMD_RAM_SIZE_BYTES);

    pinMode(PIN_DMD_A, OUTPUT);
    pinMode(PIN_DMD_B, OUTPUT);
    pinMode(PIN_DMD_CLK, OUTPUT);
    pinMode(PIN_DMD_SCLK, OUTPUT);
    pinMode(PIN_DMD_R_DATA, OUTPUT);
    pinMode(PIN_DMD_nOE, OUTPUT);

    digitalWrite(PIN_DMD_A, LOW);
    digitalWrite(PIN_DMD_B, LOW);
    digitalWrite(PIN_DMD_CLK, LOW);
    digitalWrite(PIN_DMD_SCLK, LOW);
    digitalWrite(PIN_DMD_R_DATA, HIGH);
    digitalWrite(PIN_DMD_nOE, LOW);	// экран погашен до старта скана (OE активен по HIGH)

    clearScreen(true);

    // init the scan line/ram pointer to the required start point
    bDMDByte = 0;
}

/*--------------------------------------------------------------------------------------
 Shift one byte out on DATA with CLK pulses, MSB first (GPIO registers, pins < 32)
 FIX: замедленный фронт CLK против звона в проводах (призрачные пиксели).
 Регулируйте число в обоих циклах паузы: 5 -> 10 -> 20, пока не исчезнут призраки.
--------------------------------------------------------------------------------------*/
void IRAM_ATTR DMD::shiftOutByte(byte b)
{
    const uint32_t maskData = 1UL << PIN_DMD_R_DATA;
    const uint32_t maskClk  = 1UL << PIN_DMD_CLK;
    for (int k = 7; k >= 0; k--) {
        if (b & (1 << k)) {
            GPIO.out_w1ts = maskData;
        } else {
            GPIO.out_w1tc = maskData;
        }
        GPIO.out_w1ts = maskClk;              // фронт
        for (volatile int n = 0; n < 5; n++) { }   // пауза на высоком уровне
        GPIO.out_w1tc = maskClk;              // спад
        for (volatile int n = 0; n < 5; n++) { }   // пауза на низком уровне
    }
}

/*--------------------------------------------------------------------------------------
 Set or clear a pixel at the x and y location (0,0 is the top left corner)
--------------------------------------------------------------------------------------*/
void DMD::writePixel(unsigned int bX, unsigned int bY, byte bGraphicsMode, byte bPixel)
{
    unsigned int uiDMDRAMPointer;

    if (bX >= (DMD_PIXELS_ACROSS*DisplaysWide) || bY >= (DMD_PIXELS_DOWN * DisplaysHigh)) {
	    return;
    }
    byte panel=(bX/DMD_PIXELS_ACROSS) + (DisplaysWide*(bY/DMD_PIXELS_DOWN));
    bX=(bX % DMD_PIXELS_ACROSS) + (panel<<5);
    bY=bY % DMD_PIXELS_DOWN;
    //set pointer to DMD RAM byte to be modified
    uiDMDRAMPointer = bX/8 + bY*(DisplaysTotal<<2);

    byte lookup = bPixelLookupTable[bX & 0x07];

    switch (bGraphicsMode) {
    case GRAPHICS_NORMAL:
	    if (bPixel == true)
		bDMDScreenRAM[uiDMDRAMPointer] &= ~lookup;	// zero bit is pixel on
	    else
		bDMDScreenRAM[uiDMDRAMPointer] |= lookup;	// one bit is pixel off
	    break;
    case GRAPHICS_INVERSE:
	    if (bPixel == false)
		    bDMDScreenRAM[uiDMDRAMPointer] &= ~lookup;	// zero bit is pixel on
	    else
		    bDMDScreenRAM[uiDMDRAMPointer] |= lookup;	// one bit is pixel off
	    break;
    case GRAPHICS_TOGGLE:
	    if (bPixel == true) {
		if ((bDMDScreenRAM[uiDMDRAMPointer] & lookup) == 0)
		    bDMDScreenRAM[uiDMDRAMPointer] |= lookup;	// one bit is pixel off
		else
		    bDMDScreenRAM[uiDMDRAMPointer] &= ~lookup;	// one bit is pixel off
	    }
	    break;
    case GRAPHICS_OR:
	    //only set pixels on
	    if (bPixel == true)
		    bDMDScreenRAM[uiDMDRAMPointer] &= ~lookup;	// zero bit is pixel on
	    break;
    case GRAPHICS_NOR:
	    //only clear on pixels
	    if ((bPixel == true) &&
		    ((bDMDScreenRAM[uiDMDRAMPointer] & lookup) == 0))
		    bDMDScreenRAM[uiDMDRAMPointer] |= lookup;	// one bit is pixel off
	    break;
    }
}

void DMD::drawString(int bX, int bY, const char *bChars, byte length,
		     byte bGraphicsMode)
{
    if (bX >= (DMD_PIXELS_ACROSS*DisplaysWide) || bY >= DMD_PIXELS_DOWN * DisplaysHigh)
	return;
    uint8_t height = pgm_read_byte(this->Font + FONT_HEIGHT);
    if (bY+height<0) return;

    int strWidth = 0;
	this->drawLine(bX -1 , bY, bX -1 , bY + height, GRAPHICS_INVERSE);

    for (int i = 0; i < length; i++) {
        int charWide = this->drawChar(bX+strWidth, bY, bChars[i], bGraphicsMode);
	    if (charWide > 0) {
	        strWidth += charWide ;
	        this->drawLine(bX + strWidth , bY, bX + strWidth , bY + height, GRAPHICS_INVERSE);
            strWidth++;
        } else if (charWide < 0) {
            return;
        }
        if ((bX + strWidth) >= DMD_PIXELS_ACROSS * DisplaysWide || bY >= DMD_PIXELS_DOWN * DisplaysHigh) return;
    }
}

void DMD::drawMarquee(const char *bChars, byte length, int left, int top)
{
    marqueeWidth = 0;
    for (int i = 0; i < length; i++) {
	    marqueeText[i] = bChars[i];
	    marqueeWidth += charWidth(bChars[i]) + 1;
    }
    marqueeHeight=pgm_read_byte(this->Font + FONT_HEIGHT);
    marqueeText[length] = '\0';
    marqueeOffsetY = top;
    marqueeOffsetX = left;
    marqueeLength = length;
    drawString(marqueeOffsetX, marqueeOffsetY, marqueeText, marqueeLength,
	   GRAPHICS_NORMAL);
}

boolean DMD::stepMarquee(int amountX, int amountY)
{
    boolean ret=false;
    marqueeOffsetX += amountX;
    marqueeOffsetY += amountY;
    if (marqueeOffsetX < -marqueeWidth) {
	    marqueeOffsetX = DMD_PIXELS_ACROSS * DisplaysWide;
	    clearScreen(true);
        ret=true;
    } else if (marqueeOffsetX > DMD_PIXELS_ACROSS * DisplaysWide) {
	    marqueeOffsetX = -marqueeWidth;
	    clearScreen(true);
        ret=true;
    }

    if (marqueeOffsetY < -marqueeHeight) {
	    marqueeOffsetY = DMD_PIXELS_DOWN * DisplaysHigh;
	    clearScreen(true);
        ret=true;
    } else if (marqueeOffsetY > DMD_PIXELS_DOWN * DisplaysHigh) {
	    marqueeOffsetY = -marqueeHeight;
	    clearScreen(true);
        ret=true;
    }

    // Special case horizontal scrolling to improve speed
    if (amountY==0 && amountX==-1) {
        // Shift entire screen one bit
        for (int i=0; i<DMD_RAM_SIZE_BYTES*DisplaysTotal;i++) {
            if ((i%(DisplaysWide*4)) == (DisplaysWide*4) -1) {
                bDMDScreenRAM[i]=(bDMDScreenRAM[i]<<1)+1;
            } else {
                bDMDScreenRAM[i]=(bDMDScreenRAM[i]<<1) + ((bDMDScreenRAM[i+1] & 0x80) >>7);
            }
        }

        // Redraw last char on screen
        int strWidth=marqueeOffsetX;
        for (byte i=0; i < marqueeLength; i++) {
            int wide = charWidth(marqueeText[i]);
            if (strWidth+wide >= DisplaysWide*DMD_PIXELS_ACROSS) {
                drawChar(strWidth, marqueeOffsetY,marqueeText[i],GRAPHICS_NORMAL);
                return ret;
            }
            strWidth += wide+1;
        }
    } else if (amountY==0 && amountX==1) {
        // Shift entire screen one bit
        for (int i=(DMD_RAM_SIZE_BYTES*DisplaysTotal)-1; i>=0;i--) {
            if ((i%(DisplaysWide*4)) == 0) {
                bDMDScreenRAM[i]=(bDMDScreenRAM[i]>>1)+128;
            } else {
                bDMDScreenRAM[i]=(bDMDScreenRAM[i]>>1) + ((bDMDScreenRAM[i-1] & 1) <<7);
            }
        }

        // Redraw last char on screen
        int strWidth=marqueeOffsetX;
        for (byte i=0; i < marqueeLength; i++) {
            int wide = charWidth(marqueeText[i]);
            if (strWidth+wide >= 0) {
                drawChar(strWidth, marqueeOffsetY,marqueeText[i],GRAPHICS_NORMAL);
                return ret;
            }
            strWidth += wide+1;
        }
    } else {
        drawString(marqueeOffsetX, marqueeOffsetY, marqueeText, marqueeLength,
	       GRAPHICS_NORMAL);
    }

    return ret;
}

/*--------------------------------------------------------------------------------------
 Clear the screen in DMD RAM
--------------------------------------------------------------------------------------*/
void DMD::clearScreen(byte bNormal)
{
    if (bNormal) // clear all pixels
        memset(bDMDScreenRAM,0xFF,DMD_RAM_SIZE_BYTES*DisplaysTotal);
    else // set all pixels
        memset(bDMDScreenRAM,0x00,DMD_RAM_SIZE_BYTES*DisplaysTotal);
}

/*--------------------------------------------------------------------------------------
 Draw or clear a line from x1,y1 to x2,y2
--------------------------------------------------------------------------------------*/
void DMD::drawLine(int x1, int y1, int x2, int y2, byte bGraphicsMode)
{
    int dy = y2 - y1;
    int dx = x2 - x1;
    int stepx, stepy;

    if (dy < 0) {
	    dy = -dy;
	    stepy = -1;
    } else {
	    stepy = 1;
    }
    if (dx < 0) {
	    dx = -dx;
	    stepx = -1;
    } else {
	    stepx = 1;
    }
    dy <<= 1;			// dy is now 2*dy
    dx <<= 1;			// dx is now 2*dx

    writePixel(x1, y1, bGraphicsMode, true);
    if (dx > dy) {
	    int fraction = dy - (dx >> 1);	// same as 2*dy - dx
	    while (x1 != x2) {
	        if (fraction >= 0) {
		        y1 += stepy;
		        fraction -= dx;	// same as fraction -= 2*dx
	        }
	        x1 += stepx;
	        fraction += dy;	// same as fraction -= 2*dy
	        writePixel(x1, y1, bGraphicsMode, true);
	    }
    } else {
	    int fraction = dx - (dy >> 1);
	    while (y1 != y2) {
	        if (fraction >= 0) {
		        x1 += stepx;
		        fraction -= dy;
	        }
	        y1 += stepy;
	        fraction += dx;
	        writePixel(x1, y1, bGraphicsMode, true);
	    }
    }
}

/*--------------------------------------------------------------------------------------
 Draw or clear a circle of radius r at x,y centre
--------------------------------------------------------------------------------------*/
void DMD::drawCircle(int xCenter, int yCenter, int radius,
		     byte bGraphicsMode)
{
    int x = 0;
    int y = radius;
    int p = (5 - radius * 4) / 4;

    drawCircleSub(xCenter, yCenter, x, y, bGraphicsMode);
    while (x < y) {
	    x++;
	    if (p < 0) {
	        p += 2 * x + 1;
	    } else {
	        y--;
	        p += 2 * (x - y) + 1;
	    }
	    drawCircleSub(xCenter, yCenter, x, y, bGraphicsMode);
    }
}

void DMD::drawCircleSub(int cx, int cy, int x, int y, byte bGraphicsMode)
{
    if (x == 0) {
	    writePixel(cx, cy + y, bGraphicsMode, true);
	    writePixel(cx, cy - y, bGraphicsMode, true);
	    writePixel(cx + y, cy, bGraphicsMode, true);
	    writePixel(cx - y, cy, bGraphicsMode, true);
    } else if (x == y) {
	    writePixel(cx + x, cy + y, bGraphicsMode, true);
	    writePixel(cx - x, cy + y, bGraphicsMode, true);
	    writePixel(cx + x, cy - y, bGraphicsMode, true);
	    writePixel(cx - x, cy - y, bGraphicsMode, true);
    } else if (x < y) {
	    writePixel(cx + x, cy + y, bGraphicsMode, true);
	    writePixel(cx - x, cy + y, bGraphicsMode, true);
	    writePixel(cx + x, cy - y, bGraphicsMode, true);
	    writePixel(cx - x, cy - y, bGraphicsMode, true);
	    writePixel(cx + y, cy + x, bGraphicsMode, true);
	    writePixel(cx - y, cy + x, bGraphicsMode, true);
	    writePixel(cx + y, cy - x, bGraphicsMode, true);
	    writePixel(cx - y, cy - x, bGraphicsMode, true);
    }
}

/*--------------------------------------------------------------------------------------
 Draw or clear a box(rectangle) with a single pixel border
--------------------------------------------------------------------------------------*/
void DMD::drawBox(int x1, int y1, int x2, int y2, byte bGraphicsMode)
{
    drawLine(x1, y1, x2, y1, bGraphicsMode);
    drawLine(x2, y1, x2, y2, bGraphicsMode);
    drawLine(x2, y2, x1, y2, bGraphicsMode);
    drawLine(x1, y2, x1, y1, bGraphicsMode);
}

/*--------------------------------------------------------------------------------------
 Draw or clear a filled box(rectangle) with a single pixel border
--------------------------------------------------------------------------------------*/
void DMD::drawFilledBox(int x1, int y1, int x2, int y2,
			byte bGraphicsMode)
{
    for (int b = x1; b <= x2; b++) {
	    drawLine(b, y1, b, y2, bGraphicsMode);
    }
}

/*--------------------------------------------------------------------------------------
 Draw the selected test pattern
--------------------------------------------------------------------------------------*/
void DMD::drawTestPattern(byte bPattern)
{
    unsigned int ui;

    int numPixels=DisplaysTotal * DMD_PIXELS_ACROSS * DMD_PIXELS_DOWN;
    int pixelsWide=DMD_PIXELS_ACROSS*DisplaysWide;
    for (ui = 0; ui < numPixels; ui++) {
	    switch (bPattern) {
	    case PATTERN_ALT_0:	// every alternate pixel, first pixel on
		    if ((ui & pixelsWide) == 0)
		        writePixel((ui & (pixelsWide-1)), ((ui & ~(pixelsWide-1)) / pixelsWide), GRAPHICS_NORMAL, ui & 1);
		    else
		        writePixel((ui & (pixelsWide-1)), ((ui & ~(pixelsWide-1)) / pixelsWide), GRAPHICS_NORMAL, !(ui & 1));
		    break;
	    case PATTERN_ALT_1:	// every alternate pixel, first pixel off
		    if ((ui & pixelsWide) == 0)
		        writePixel((ui & (pixelsWide-1)), ((ui & ~(pixelsWide-1)) / pixelsWide), GRAPHICS_NORMAL, !(ui & 1));
		    else
		        writePixel((ui & (pixelsWide-1)), ((ui & ~(pixelsWide-1)) / pixelsWide), GRAPHICS_NORMAL, ui & 1);
		    break;
	    case PATTERN_STRIPE_0:	// vertical stripes, first stripe on
		    writePixel((ui & (pixelsWide-1)), ((ui & ~(pixelsWide-1)) / pixelsWide), GRAPHICS_NORMAL, ui & 1);
		    break;
	    case PATTERN_STRIPE_1:	// vertical stripes, first stripe off
		    writePixel((ui & (pixelsWide-1)), ((ui & ~(pixelsWide-1)) / pixelsWide), GRAPHICS_NORMAL, !(ui & 1));
		    break;
        }
    }
}

/*--------------------------------------------------------------------------------------
 Scan the dot matrix LED panel display, from the RAM mirror out to the display hardware.
 Call 4 times to scan the whole display which is made up of 4 interleaved rows
 within the 16 total rows.

 ВЫПОЛНЯЕТСЯ В ПРЕРЫВАНИИ: всё содержимое — только регистры GPIO и IRAM-код.
 Никаких digitalRead/digitalWrite (они во flash — при активности Wi-Fi
 кэш инструкций отключается и ISR зависает, отсюда Interrupt wdt timeout
 и перезагрузки при работе точки доступа).

 ПОЛЯРНОСТЬ OE В ЭТОЙ СБОРКЕ: OE активен по HIGH.
   LOW  — строка погашена;
   HIGH — строка светится до следующего скана.

 Порядок на вызов:
   1) выдать строку данных (shiftOutByte, DATA+CLK);
   2) погасить nOE (LOW), дать строке погаснуть;
   3) защёлкнуть данные (SCLK: HIGH -> LOW);
   4) выбрать строку A/B;
   5) пауза на устойку, затем резервная диммерная пауза (потолок 300 мкс);
   6) открыть nOE (HIGH) — строка светится.

 Бланк кадров: пиксель включён при бите 0, поэтому «пустой» кадр — 0xFF.
 КАДР = 4 вызова скана (4 группы строк): счётчик кадров растёт только
 когда bDMDByte заворачивается на 0.
--------------------------------------------------------------------------------------*/
void IRAM_ATTR DMD::scanDisplayBySPI()
{
    // ---- бланк кадров (основной механизм яркости) ----
    static byte frameCnt = 0;
    bool blank = (dmdFrameM > 1) && (frameCnt % dmdFrameM >= dmdFrameK);

    int rowsize=DisplaysTotal<<2;
    int offset=rowsize * bDMDByte;

    for (int i=0; i<rowsize; i++) {
        // пиксель включён при бите 0: «пустой» кадр = 0xFF
        shiftOutByte(blank ? 0xFF : bDMDScreenRAM[offset+i+row3]);
        shiftOutByte(blank ? 0xFF : bDMDScreenRAM[offset+i+row2]);
        shiftOutByte(blank ? 0xFF : bDMDScreenRAM[offset+i+row1]);
        shiftOutByte(blank ? 0xFF : bDMDScreenRAM[offset+i]);
    }

    fastPinWrite(PIN_DMD_nOE, false);           // гасим строку (OE активен по HIGH)
    delayMicroseconds(15);                       // FIX: строке нужно ~3-5 мкс на полный разряд
    fastPinWrite(PIN_DMD_SCLK, true);           // защёлкиваем данные
    fastPinWrite(PIN_DMD_SCLK, false);

    switch (bDMDByte) {
    case 0:			// row 1, 5, 9, 13 were clocked out
        fastPinWrite(PIN_DMD_A, false);
        fastPinWrite(PIN_DMD_B, false);
        bDMDByte=1;
        break;
    case 1:			// row 2, 6, 10, 14 were clocked out
        fastPinWrite(PIN_DMD_A, true);
        fastPinWrite(PIN_DMD_B, false);
        bDMDByte=2;
        break;
    case 2:			// row 3, 7, 11, 15 were clocked out
        fastPinWrite(PIN_DMD_A, false);
        fastPinWrite(PIN_DMD_B, true);
        bDMDByte=3;
        break;
    case 3:			// row 4, 8, 12, 16 were clocked out
        fastPinWrite(PIN_DMD_A, true);
        fastPinWrite(PIN_DMD_B, true);
        bDMDByte=0;
        break;
    }

    // полный кадр завершён (четвёртая группа строк выгружена) — считаем его
    if (bDMDByte == 0) {
        frameCnt++;
    }

    delayMicroseconds(30);                      // FIX: строка settling до открытия OE

    // Резервная плавная подстройка яркости. В бланковом кадре OE всё равно
    // не зажигается — пауза там бессмысленна и только ест CPU: пропускаем её.
    // Так ночной режим (M=4 + пауза в горящих кадрах) держит среднюю
    // нагрузку на CPU ~25% и не трогает Wi-Fi.
    if (!blank && dmdBrightness < 255) {
        uint32_t pause = ((uint32_t)(255 - dmdBrightness) * 300UL) / 255UL;
        if (pause > 300) pause = 300;
        delayMicroseconds(pause);
    }

    fastPinWrite(PIN_DMD_nOE, true);            // зажигаем строку
}

void DMD::selectFont(const uint8_t * font)
{
    this->Font = font;
}

int DMD::drawChar(const int bX, const int bY, const unsigned char letter, byte bGraphicsMode)
{
    if (bX > (DMD_PIXELS_ACROSS*DisplaysWide) || bY > (DMD_PIXELS_DOWN*DisplaysHigh) ) return -1;
    unsigned char c = letter;
    uint8_t height = pgm_read_byte(this->Font + FONT_HEIGHT);
    if (c == ' ') {
	    int charWide = charWidth(' ');
	    this->drawFilledBox(bX, bY, bX + charWide, bY + height, GRAPHICS_INVERSE);
	    return charWide;
    }
    uint8_t width = 0;
    uint8_t bytes = (height + 7) / 8;

    uint8_t firstChar = pgm_read_byte(this->Font + FONT_FIRST_CHAR);
    uint8_t charCount = pgm_read_byte(this->Font + FONT_CHAR_COUNT);

    uint16_t index = 0;

    if (c < firstChar || c >= (firstChar + charCount)) return 0;
    c -= firstChar;

    if (pgm_read_byte(this->Font + FONT_LENGTH) == 0
	    && pgm_read_byte(this->Font + FONT_LENGTH + 1) == 0) {
	    // zero length is flag indicating fixed width font (array does not contain width data entries)
	    width = pgm_read_byte(this->Font + FONT_FIXED_WIDTH);
	    index = c * bytes * width + FONT_WIDTH_TABLE;
    } else {
	    // variable width font, read width data, to get the index
	    for (uint8_t i = 0; i < c; i++) {
	        index += pgm_read_byte(this->Font + FONT_WIDTH_TABLE + i);
	    }
	    index = index * bytes + charCount + FONT_WIDTH_TABLE;
	    width = pgm_read_byte(this->Font + FONT_WIDTH_TABLE + c);
    }
    if (bX < -width || bY < -height) return width;

    // last but not least, draw the character
    for (uint8_t j = 0; j < width; j++) { // Width
	    for (uint8_t i = bytes - 1; i < 254; i--) { // Vertical Bytes
	        uint8_t data = pgm_read_byte(this->Font + index + j + (i * width));
		    int offset = (i * 8);
		    if ((i == bytes - 1) && bytes > 1) {
		        offset = height - 8;
            }
	        for (uint8_t k = 0; k < 8; k++) { // Vertical bits
		        if ((offset+k >= i*8) && (offset+k <= height)) {
		            if (data & (1 << k)) {
			            writePixel(bX + j, bY + offset + k, bGraphicsMode, true);
		            } else {
			            writePixel(bX + j, bY + offset + k, bGraphicsMode, false);
		            }
		        }
	        }
	    }
    }
    return width;
}

int DMD::charWidth(const unsigned char letter)
{
    unsigned char c = letter;
    // Space is often not included in font so use width of 'n'
    if (c == ' ') c = 'n';
    uint8_t width = 0;

    uint8_t firstChar = pgm_read_byte(this->Font + FONT_FIRST_CHAR);
    uint8_t charCount = pgm_read_byte(this->Font + FONT_CHAR_COUNT);

    uint16_t index = 0;

    if (c < firstChar || c >= (firstChar + charCount)) {
	    return 0;
    }
    c -= firstChar;

    if (pgm_read_byte(this->Font + FONT_LENGTH) == 0
	&& pgm_read_byte(this->Font + FONT_LENGTH + 1) == 0) {
	    // zero length is flag indicating fixed width font (array does not contain width data entries)
	    width = pgm_read_byte(this->Font + FONT_FIXED_WIDTH);
    } else {
	    // variable width font, read width data
	    width = pgm_read_byte(this->Font + FONT_WIDTH_TABLE + c);
    }
    return width;
}
