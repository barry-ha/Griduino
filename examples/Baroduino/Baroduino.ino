// Please format this file with clang before check-in to GitHub
/*
  Baroduino - a graphing 3-day barometer
            A standalone example program to demonstrate BMP388 or BMP390 barometric sensor

  Version history:
            2026-12-25 v1.17 matched graph screen, logging and main loop to latest Griduino
            2026-11-01 update logger.h to match latest Griduino
            2024-01-17 replaced Adafruit_Touchscreen with my own Resistive_Touch_Screen library
            2021-02-02 this example program was merged into the main Griduino.ino program
            2021-01-30 added support for BMP390 and latest Adafruit_BMP3XX library, v0.31
            2020-12-19 v0.30 published to the GitHub downloads folder (no functional change)
            2020-10-02 v0.24 published to the GitHub downloads folder
            2020-09-18 this is really two independent functions: (1)data logger, (2)visualizer
            2020-08-27 save unit setting (english/metric) in nonvolatile RAM
            2020-08-24 start rewriting user interface
            2020-05-18 added NeoPixel control to illustrate technique
            2020-05-12 updated TouchScreen code
            2020-03-05 replaced physical button design with touchscreen
            2019-12-18 created from example by John KM7O

  Software: Barry Hansen, K7BWH, barry@k7bwh.com, Seattle, WA
  Hardware: John Vanderbeck, KM7O, Seattle, WA

  Purpose:  What can you do with a barometer that knows the time of day? Graph it!
            This program timestamps each reading and stores a history.
            It graphs the most recent 3 days.
            It saves the readings in non-volatile memory and re-displays them on power-up.
            Its RTC (realtime clock) is updated from the GPS satellite network.

            +---------------------------------------+
            | date          Baroduino         hh:mm |
            | #sat         29.97 inHg            ss |
            |  30.5+-----------------------------+  | <- yTop
            |      |         |         |         |  |
            |      |         |         |         |  |
            |      |         |         |         |  |
            | 30.0 +  -  -  -  -  -  -  -  -  -  +  | <- yMid
            |      |         |         |         |  |
            |      |         |         |         |  |
            |      |         |         |  Today  |  |
            | 29.5 +-----------------------------+  | <- yBot
            |         10/18     10/19     10/20     |
            +------:---------:---------:---------:--+
                   xDay1     xDay2     xDay3     xRight

  Units of Time:
         This relies on "TimeLib.h" which uses "time_t" to represent time.
         The basic unit of time (time_t) is the number of seconds since Jan 1, 1970,
         a compact 4-byte integer.
         https://github.com/PaulStoffregen/Time

  Units of Pressure:
         hPa is the abbreviated name for hectopascal (100 x 1 pascal) pressure
         units which are exactly equal to millibar pressure unit (mb or mbar):

         100 Pascals = 1 hPa = 1 millibar.

         The hectopascal or millibar is the preferred unit for reporting barometric
         or atmospheric pressure in European and many other countries.
         The Adafruit BMP388 Precision Barometric Pressure sensor reports pressure
         in 'float' values of Pascals.

         In the USA and other backward countries that failed to adopt SI units,
         barometric pressure is reported as inches-mercury (inHg).

         1 pascal = 0.000295333727 inches of mercury, or
         1 inch Hg = 3386.39 Pascal
         So if you take the Pascal value of say 100734 and divide by 3386.39 you'll get 29.72 inHg.

         The BMP388 sensor has a relative accuracy of 8 Pascals, which translates to
         about +/- 0.5 meter of altitude.

  How the pressure history log works to reduce wear on the flash memory chip:
        Every 15 minutes: logPressure() calls the new appendHistory(),
        which adds one 16-byte reading to the end of barometr.dat.
        It no longer truncates and rewrites more than 6 KB.

        Full rewrite: this only happens when the file is missing or if it
        has the wrong header (the first time after this update, for example),
        or when it reaches 2 × maxReadings records. That's about once every 4 days,
        and the file stays under about 12.4 KB.

        On boot: loadHistory() reads the most recent 384 readings, however many
        have been appended, and puts the newest at the end of pressureStack.

  Real Time Clock:
         The real time clock in the Adafruit Ultimate GPS is not directly readable nor
         accessible from the Arduino. It's definitely not writeable. It's only internal
         to the GPS. Once the battery is installed, and the GPS gets its first data
         reception from satellites it will set the internal RTC. Then as long as the
         battery is installed, this program can read the time from the GPS as normal.
         Even without a current "gps fix" the time will be correct.
         The RTC timezone cannot be changed, it is always UTC.

  Tested with:
         1. Arduino Feather M4 Express (120 MHz SAMD51)     https://www.adafruit.com/product/3857

         2. Adafruit Ultimate GPS                           https://www.adafruit.com/product/746

         3. Adafruit 3.2" TFT color LCD display ILI-9341    https://www.adafruit.com/product/1743

         4. Adafruit BMP388 Barometric Pressure, SPI        https://www.adafruit.com/product/3966
            Adafruit BMP390                                 https://www.adafruit.com/product/4816
            Adafruit BMP280 Barometric Pressure, I2C        https://www.adafruit.com/product/2651

*/

#if defined(SAMD_SERIES)
#warning----- Compiling for Arduino Feather M4 Express -----
#else
#error Hardware platform unknown.
#endif

#include <Adafruit_ILI9341.h>         // TFT color display library
#include <Resistive_Touch_Screen.h>   // my library replaces the lame Adafruit/Adafruit_TouchScreen
#include <Adafruit_GPS.h>             // Ultimate GPS library
#include <TimeLib.h>                  // time_t=seconds since Jan 1, 1970, https://github.com/PaulStoffregen/Time
#include <Adafruit_NeoPixel.h>        // On-board color addressable LED
#include <Adafruit_BMP3XX.h>          // Precision barometric and temperature sensor
#include <elapsedMillis.h>            // Scheduling intervals in main loop
#include "constants.h"                // Griduino constants, colors, typedefs
#include "hardware.h"                 // Griduino pin definitions
#include "logger.h"                   // conditional printing to Serial port
#include "save_restore.h"             // save/restore configuration data to SDRAM
#include "model_baro.h"               // Model of a barometer that stores 3-day history
#include "TextField.h"                // Optimize TFT display text for proportional fonts

// ------- Identity for splash screen and console --------
#define BAROGRAPH_TITLE "Baroduino"

// #define SHOW_TOUCH_TARGET   // comment out for production

//--------------CONFIG--------------
// float elevCorr = 4241;  // elevation correction in Pa,
// use difference between altimeter setting and station pressure: https://www.weather.gov/epz/wxcalc_altimetersetting
// float elevCorr = 0;    // unused for now

float fMaxPa = 102000;   // top bar of graph: highest pressure rounded UP to nearest multiple of 2000 Pa
float fMinPa = 98000;    // bot bar of graph: lowest pressure rounded DOWN to nearest multiple of 2000 Pa

float fMaxHg = 30.6;   // top axis of graph: upper bound of graph, inHg
float fMinHg = 29.4;   // bot axis of graph: bound of graph, inHg

// Use the following to control how much the initial graph fills the display.
// Smaller numbers give bigger, more dynamic graph.
// Larger numbers make the first graph look smaller and smoother.
const float PA_RES = 400.0;   // metric y-axis resolution, ie, nearest 2000 Pa (20 hPa)
const float HG_RES = 0.2;     // english y-axis resolution, ie, nearest 0.2 inHg

enum units { eMetric,
             eEnglish };
int gUnits = eEnglish;   // units on startup: 0=metric=millibars, 1=english=inches mercury

// ---------- extern
extern void mapTouchToScreen(TSPoint touch, Point *screen, int orientation);
extern void setFontSize(int font);   // TextField.cpp

// ========== forward reference ================================
int loadConfigUnits();
void saveConfigUnits();

// ---------- TFT display
Adafruit_ILI9341 tft = Adafruit_ILI9341(TFT_CS, TFT_DC);

// ---------- Touch Screen
Resistive_Touch_Screen tsn(PIN_XP, PIN_YP, PIN_XM, PIN_YM, XP_XM_OHMS);

// ---------- lat/long and date/time conversion utilities
// Grids grid = Grids();
Dates date = Dates();

// ---------- NeoPixel
#define NUMPIXELS 1   // Feather M4 has one NeoPixel on board
Adafruit_NeoPixel pixel = Adafruit_NeoPixel(NUMPIXELS, PIN_NEOPIXEL, NEO_GRB + NEO_KHZ800);

const uint32_t colorRed    = pixel.Color(HALFBR, OFF, OFF);
const uint32_t colorGreen  = pixel.Color(OFF, HALFBR, OFF);
const uint32_t colorBlue   = pixel.Color(OFF, OFF, BRIGHT);
const uint32_t colorPurple = pixel.Color(HALFBR, OFF, HALFBR);

// ---------- Barometric and Temperature Sensor
// Adafruit_BMP3XX baro;   // hardware SPI

// Hardware serial port for USB
Logger logger = Logger();

// Hardware serial port for GPS
Adafruit_GPS GPS(&Serial1);   // https://github.com/adafruit/Adafruit_GPS

// ------------ definitions
const int howLongToWait = 6;   // max number of seconds at startup waiting for Serial port to console

// ============== helpers ======================================
void floatToCharArray(char *result, int maxlen, double fValue, int decimalPlaces) {
  String temp = String(fValue, decimalPlaces);
  temp.toCharArray(result, maxlen);
}

//==============================================================
//
//      BarometerModel
//      "Class BarometerModel" is intended to be identical
//      for both Griduino and the Baroduino example
//
//    This model collects data from the BMP280 or BMP388 barometric pressure
//    and temperature sensors on a schedule determined by the Controller.
//
//    288px wide graph ==> 96 px/day ==> 4px/hour ==> log pressure every 15 minutes
//
//==============================================================

bool redrawGraph       = true;   // true=request graph be drawn
bool waitingForRTC     = true;   // true=waiting for GPS hardware to give us the first valid date/time
time_t lastGraphedTime = 0;      // timestamp of newest reading on the graph

BarometerModel baroModel;   // create instance of the model

// ======== unit tests =========================================
#ifdef RUN_UNIT_TESTS
void initTestStepValues() {
  // inject a straight line constant value and visually verify graph scaling
  // add test pressure values:
  //      y = { 1000, 1020, 1040 }
  int numTestData    = 12;             // add this many entries of test data
  float fakePressure = 1000.1 * 100;   // first value
  //                              ss,mm,hh, dow, dd,mm,yy
  TimeElements tm = TimeElements{0, 0, 0, 1, 23, 10, 2020 - 1970};   // 23 Oct 2020 on Sun at 12:00:00 am
  time_t fakeTime = makeTime(tm);

  char sDate[24];   // strlen("1999-12-31 at 00:11:22") = 22
  date.datetimeToString(sDate, sizeof(sDate), fakeTime);
  logger.log(BARO, DEBUG, "initTestStepValue() starting date: %s", sDate);

  // ---test: 1000 hPa---
  for (int ii = 0; ii < numTestData; ii++) {
    fakeTime += 15 * SECS_PER_MIN;
    baroModel.testRememberPressure(fakePressure, fakeTime);   // inject several samples of the same value
  }

  // ---test: 1020 hPa---
  fakePressure = 1020.0 * 100;
  for (int ii = 0; ii < numTestData; ii++) {
    fakeTime += 15 * SECS_PER_MIN;
    baroModel.testRememberPressure(fakePressure, fakeTime);   // inject several samples of the same value
  }

  // ---test: 1040 hPa---
  fakePressure = 1039.9 * 100;
  for (int ii = 0; ii < numTestData; ii++) {
    fakeTime += 15 * SECS_PER_MIN;
    baroModel.testRememberPressure(fakePressure, fakeTime);   // inject several samples of the same value
  }
}

void initTestSineWave() {
  // add test data:
  //      sine wave from 990 to 1030 hPa, with period of 12 hours
  //      y = 1010.0hPa + 20*sin(w)   where 'w' goes from 0..2pi in the desired period
  //      timestamps start today at midnight, every 15 minutes
  int numTestData = lastIndex / 5;   // add this many entries of test data
  float offsetPa  = 1020.0 * 100;    // readings are saved in Pa (not hPa)
  float amplitude = 10.1 * 100;      // readings are saved in Pa (not hPa)

  //                                 ss,mm,hh, dow, dd,mm,yy
  // TimeElements tm   = TimeElements{1, 2, 3,  4,   5, 6, 7};   // 1977-06-05 on Wed at 03:02:01
  // TimeElements tm   = TimeElements{0, 0, 0,  1,  26, 9,20};   // 26 Sept 1990 on Sun at 12:00:00 am
  TimeElements tm      = TimeElements{0, 30, 6, 1, 2, 11, 56};   //  2 Nov  2026 on Sun at  6:30:00 am
  time_t todayMidnight = makeTime(tm);

  for (int ii = 0; ii < numTestData; ii++) {
    float w            = 2.0 * PI * ii / numTestData;
    float fakePressure = offsetPa + amplitude * sin(w);
    time_t fakeTime    = todayMidnight + ii * 15 * SECS_PER_MIN;
    baroModel.testRememberPressure(fakePressure, fakeTime);

    char sDate[24], sPressure[16], msg[100];   // debug
    date.datetimeToString(sDate, sizeof(sDate), fakeTime);
    floatToCharArray(sPressure, sizeof(sPressure), fakePressure, 1);
    snprintf(msg, sizeof(msg), "%d. pressure(%s) at %s", ii, sPressure, sDate);
    logger.log(BARO, DEBUG, msg);
  }
}
#endif   // RUN_UNIT_TESTS

// ========== splash screen helpers ============================
// splash screen layout
#define yRow1 54           // program title: "Barograph"
#define yRow2 yRow1 + 28   // program version
#define yRow3 yRow2 + 48   // author line 1
#define yRow4 yRow3 + 32   // author line 2

TextField txtSplash[] = {
    //        text               x,y       color
    {BAROGRAPH_TITLE, -1, yRow1, cTEXTCOLOR, ALIGNCENTER},   // [0] program title, centered
    {PROGRAM_VERSION, -1, yRow2, cLABEL, ALIGNCENTER},       // [1] normal size text, centered
    {PROGRAM_LINE1, -1, yRow3, cLABEL, ALIGNCENTER},         // [2] credits line 1, centered
    {PROGRAM_LINE2, -1, yRow4, cLABEL, ALIGNCENTER},         // [3] credits line 2, centered
    {"Compiled " PROGRAM_COMPILED,
     -1, 228, cTEXTCOLOR, ALIGNCENTER},   // [4] "Compiled", bottom row
};
const int numSplashFields = sizeof(txtSplash) / sizeof(TextField);

void startSplashScreen() {
  clearScreen();                                         // clear screen
  txtSplash[0].setBackground(cBACKGROUND);               // set background for all TextFields
  TextField::setTextDirty(txtSplash, numSplashFields);   // make sure all fields are updated

  setFontSize(12);
  for (int ii = 0; ii < 4; ii++) {
    txtSplash[ii].print();
  }

  setFontSize(9);
  for (int ii = 4; ii < numSplashFields; ii++) {
    txtSplash[ii].print();
  }
}

// ========== graph screen layout ==============================
const int graphHeight   = 160;                  // in pixels
const int pixelsPerHour = 4;                    // 4 px/hr graph
const int pixelsPerDay  = pixelsPerHour * 24;   // 4 px/hr * 24 hr/day = 96 px/day

const int MARGIN = 6;   // reserve an outer blank margin on all sides

// to center the graph: xDay1 = [(total screen width) - (reserved margins) - (graph width)]/2 + margin
//                      xDay1 = [(320 px) - (2*6 px) - (3*96 px)]/2 + 6
//                      xDay1 = 16
const int xDay1 = MARGIN + 10;   // pixels
const int xDay2 = xDay1 + pixelsPerDay;
const int xDay3 = xDay2 + pixelsPerDay;

const int xRight = xDay3 + pixelsPerDay;

const int TEXTHEIGHT = 16;   // text line spacing, pixels
const int DESCENDERS = 6;    // proportional font descenders may go 6 pixels below baseline
const int yBot       = gScreenHeight - MARGIN - DESCENDERS - TEXTHEIGHT;
const int yTop       = yBot - graphHeight;

// ========== text screen layout ===================================
void clearScreen() {   // clear entire screen
  tft.fillScreen(cBACKGROUND);
}

void clearRows(int startRow, int numRows) {   // clear selected rows
  tft.fillRect(0, startRow, tft.width(), numRows, cBACKGROUND);
}

// ----- screen text
// names for the array indexes, must be named in same order as array below
enum txtIndex {
  eTitle = 0,
  eDate,
  eNumSat,
  eTimeHHMM,
  eTimeSS,
  valPressure,
  unitPressure,
};

// ----- static + dynamic screen text, same layout as Griduino's view_baro.h
// clang-format off
#define numBaroFields 7
TextField txtBaro[numBaroFields] = {
    {BAROGRAPH_TITLE, -1, gyTitle, cTITLE, ALIGNCENTER, eFONTSMALLEST},   // [eTitle] screen title, centered
    {"01-02",     60, 18,      cWARN,    ALIGNLEFT,   eFONTSMALLEST},     // [eDate]
    {"0#",        60, 36,      cWARN,    ALIGNLEFT,   eFONTSMALLEST},     // [eNumSat]
    {"12:34",    276, 18,      cWARN,    ALIGNRIGHT,  eFONTSMALLEST},     // [eTimeHHMM]
    {"56",       276, 36,      cWARN,    ALIGNRIGHT,  eFONTSMALLEST},     // [eTimeSS]
    {"30.000",   162, 46, ILI9341_WHITE, ALIGNRIGHT,  eFONTSMALL},        // [valPressure]
    {"inHg",     180, 46, ILI9341_WHITE, ALIGNLEFT,   eFONTSMALL},        // [unitPressure]
};
// clang-format on

void startScreen() {
  // clear the whole screen and draw everything
  // needed at startup and when units change, because the metric scale's
  // labels extend below the area that is erased by showReadings()
  clearScreen();
  txtBaro[0].setBackground(cBACKGROUND);             // set background for all TextFields
  TextField::setTextDirty(txtBaro, numBaroFields);   // make sure all fields are updated

  showTimeOfDay();
  showReadings();
}

void showReadings() {
  // erase only the graph area, not the whole screen, to reduce blinking
  // +2 rows = the bottom axis, and the lower edge of any dots plotted on it
  clearRows(yTop, graphHeight + 2);

  float pascals = baroModel.getBaroPressure();
  printPressure(pascals);
  tickMarks(3, 5);     // draw 8 short ticks every day (24hr/8ticks = 3-hour intervals, 5 px high)
  tickMarks(12, 10);   // draw 2 long ticks every day (24hr/2ticks = 12-hour intervals, 10 px high)
  autoScaleGraph();    // update fMinPa/fMaxPa limits on vertical scale

  // minor scale marks: we think 8 marks looks good along the vertical scale
  int interval = (int)((fMaxPa - fMinPa) / 8);
  scaleMarks(interval, 6);   // args: (pressure in Pa, length in pixels)
  // major scale marks: we think 4 marks looks good
  scaleMarks(interval * 2, 10);
  drawScale();

  if (timeStatus() == timeSet) {
    drawGraph();
  } else {
    TextField wait = TextField{"Waiting for real-time clock", 12, 100, cTITLE, ALIGNCENTER};
    wait.print();
  }

  // the graph is now up to date
  lastGraphedTime = baroModel.pressureStack[lastIndex].time;
  redrawGraph     = false;
}

void showTimeOfDay() {
  // fetch RTC and display it on screen
  char msg[12];   // strlen("12:34:56") = 8
  int mo, dd, hh, mm, ss;
  if (timeStatus() == timeNotSet) {
    mo = dd = hh = mm = ss = 0;
  } else {
    time_t tt = now();
    mo        = month(tt);
    dd        = day(tt);
    hh        = hour(tt);
    mm        = minute(tt);
    ss        = second(tt);
  }

  snprintf(msg, sizeof(msg), "%d-%02d", mo, dd);
  txtBaro[eDate].print(msg);

  snprintf(msg, sizeof(msg), "%d#", GPS.satellites);
  txtBaro[eNumSat].print(msg);   // show number of satellites, help give sense of positional accuracy

  snprintf(msg, sizeof(msg), "%02d:%02d", hh, mm);
  txtBaro[eTimeHHMM].print(msg);   // show time, help identify when RTC stops

  snprintf(msg, sizeof(msg), "%02d", ss);
  txtBaro[eTimeSS].print(msg);
}

// ----- print current value of pressure reading
// input: pressure in Pascals
void printPressure(float pascals) {
  char *sUnits;
  char inHg[] = "inHg";
  char hPa[]  = "hPa";
  float fPressure;
  int decimals = 1;
  if (gUnits == eEnglish) {
    fPressure = pascals / PASCALS_PER_INCHES_MERCURY;
    sUnits    = inHg;
    decimals  = 3;
  } else {
    fPressure = pascals / 100;
    sUnits    = hPa;
    decimals  = 1;
  }

  txtBaro[eTitle].print();
  txtBaro[valPressure].print(fPressure, decimals);
  txtBaro[unitPressure].print(sUnits);
}

void tickMarks(int t, int h) {
  // draw tick marks for the horizontal axis
  // input: t = hours
  //        h = height of tick mark, pixels
  int deltaX = t * pixelsPerHour;
  for (int x = xRight; x > xDay1; x = x - deltaX) {
    tft.drawLine(x, yBot, x, yBot - h, cSCALECOLOR);
  }
}

void autoScaleGraph() {
  // find min/max limits of vertical scale on graph
  // * find lowest and highest values of pressure stored in array
  // * Metric display:
  //   - set 'fMinPa' to lowest recorded pressure rounded DOWN to nearest multiple of 2000 Pa
  //   - set 'fMaxPa' to highest recorded pressure rounded UP to nearest multiple of 2000 Pa
  // * English display:
  //   - set 'fMinHg' to lowest pressure rounded DOWN to nearest multiple of 0.2 inHg
  //   - set 'fMaxHg' to highest pressure rounded UP to nearest multiple of 0.2 inHg

  float lowestPa  = 1E30;   // start at larger than real pressures, to find minimum
  float highestPa = 0.0;    // start at smaller than real pressures, to find maximum
  bool bEmpty     = true;   // assume stored pressure array is full of zeros
  for (int ii = 0; ii <= lastIndex; ii++) {
    // if element has zero pressure, then it is empty
    if (baroModel.pressureStack[ii].pressure > 0) {
      lowestPa  = min(baroModel.pressureStack[ii].pressure, lowestPa);
      highestPa = max(baroModel.pressureStack[ii].pressure, highestPa);
      bEmpty    = false;
    }
  }
  if (bEmpty) {
    // no data in array, set default range so program doesn't divide-by-zero
    lowestPa  = 95000.0 + 0.1;
    highestPa = 105000.0 - 0.1;
  }

  // metric: round up/down the extremes to calculate graph limits in Pa
  fMinPa = (int)(lowestPa / PA_RES) * PA_RES;
  fMaxPa = (int)((highestPa / PA_RES) + 1) * PA_RES;

  // english: calculate graph limits in inHg
  float lowestHg  = lowestPa * INCHES_MERCURY_PER_PASCAL;
  float highestHg = highestPa * INCHES_MERCURY_PER_PASCAL;

  fMinHg = (int)(lowestHg / HG_RES) * HG_RES;
  fMaxHg = (int)((highestHg / HG_RES) + 1) * HG_RES;

  logger.logTwoFloats(BARO, DEBUG, ": Minimum and maximum reported pressure = (%s, %s) Pa", lowestPa, 2, highestPa, 2);
  logger.logTwoFloats(BARO, DEBUG, ": Minimum and maximum vertical scale = (%s, %s) Pa", fMinPa, 2, fMaxPa, 2);
  logger.logTwoFloats(BARO, DEBUG, ": Minimum and maximum reported pressure = (%s, %s) inHg", lowestHg, 2, highestHg, 2);
  logger.logTwoFloats(BARO, DEBUG, ": Minimum and maximum vertical scale = (%s, %s) inHg", fMinHg, 2, fMaxHg, 2);
}

void scaleMarks(int p, int len) {
  // draw scale marks for the vertical axis
  // input: p = pascal intervals
  //        len = length of mark, pixels
  int y = yBot;
  //           map(val, fromLow,fromHigh,   toLow,toHigh )
  int deltay = map(p, 0, fMaxPa - fMinPa, 0, graphHeight);
  for (y = yBot; y > yBot - graphHeight + 5; y = y - deltay) {
    tft.drawLine(xDay1, y, xDay1 + len, y, cSCALECOLOR);     // mark left edge
    tft.drawLine(xRight, y, xRight - len, y, cSCALECOLOR);   // mark right edge
  }
}

void superimposeLabel(int x, int y, double value, int precision) {
  // to save screen space, the scale numbers are written right on top of the vertical axis
  // x,y = lower left corner of text (baseline) to write
  Point ll = {x, y};

  // measure size of text that will be written
  int16_t x1, y1;
  uint16_t w, h;
  tft.getTextBounds("1234", ll.x, ll.y, &x1, &y1, &w, &h);

  // erase area for text, plus a few extra pixels for border
  tft.fillRect(x1 - 2, y1 - 1, w + 4, h + 2, cBACKGROUND);
  // tft.drawRect(x1-2,y1-1,  w+4,h+2,  ILI9341_RED);  // debug

  tft.setCursor(ll.x, ll.y);
  tft.print(value, precision);
}

enum { eTODAY,
       eDATETODAY,
       eYESTERDAY,
       eDAYBEFORE };
TextField txtDate[] = {
    TextField{"Today", xDay3 + 20, yBot - TEXTHEIGHT + 2, ILI9341_CYAN, 9},   // [eTODAY]
    TextField{"8/25", xDay3 + 34, yBot + TEXTHEIGHT + 2, ILI9341_CYAN, 9},    // [eDATETODAY]
    TextField{"8/24", xDay2 + 34, yBot + TEXTHEIGHT + 2, ILI9341_CYAN, 9},    // [eYESTERDAY]
    TextField{"8/23", xDay1 + 34, yBot + TEXTHEIGHT + 2, ILI9341_CYAN, 9},    // [eDAYBEFORE]
};
const int numDates = sizeof(txtDate) / sizeof(txtDate[0]);

void drawScale() {
  // draw horizontal lines
  const int yLine1 = yBot - graphHeight;
  const int yLine2 = yBot;
  const int yMid   = (yLine1 + yLine2) / 2;
  tft.drawLine(xDay1, yLine1, xRight, yLine1, cSCALECOLOR);
  tft.drawLine(xDay1, yLine2, xRight, yLine2, cSCALECOLOR);
  for (int ii = xDay1; ii < xRight; ii += 10) {   // dotted line
    tft.drawPixel(ii, yMid, cSCALECOLOR);
    tft.drawPixel(ii + 1, yMid, cSCALECOLOR);
  }

  // draw vertical lines
  tft.drawLine(xDay1, yBot - graphHeight, xDay1, yBot, cSCALECOLOR);
  tft.drawLine(xDay2, yBot - graphHeight, xDay2, yBot, cSCALECOLOR);
  tft.drawLine(xDay3, yBot - graphHeight, xDay3, yBot, cSCALECOLOR);
  tft.drawLine(xRight, yBot - graphHeight, xRight, yBot, cSCALECOLOR);

  // write limits of pressure scale in consistent units
  setFontSize(9);
  tft.setTextColor(ILI9341_CYAN);
  if (gUnits == eEnglish) {
    // english: inches mercury (inHg)
    superimposeLabel(MARGIN, yBot - TEXTHEIGHT / 3, fMinHg, 1);
    superimposeLabel(MARGIN, yBot - graphHeight + TEXTHEIGHT / 3, fMaxHg, 1);
    superimposeLabel(MARGIN, yBot - graphHeight / 2 + TEXTHEIGHT / 3, (fMinHg + (fMaxHg - fMinHg) / 2), 1);
  } else {
    // metric: hecto-Pascal (hPa)
    superimposeLabel(MARGIN, yBot + TEXTHEIGHT / 3, (fMinPa / 100), 0);
    superimposeLabel(MARGIN, yBot - graphHeight + TEXTHEIGHT / 3, (fMaxPa / 100), 0);
    superimposeLabel(MARGIN, yBot - graphHeight / 2 + TEXTHEIGHT / 3, (fMinPa + (fMaxPa - fMinPa) / 2) / 100, 0);
  }

  // labels along horizontal axis

  // get today's date from the RTC (real time clock)
  time_t today     = now();
  time_t yesterday = today - SECS_PER_DAY;
  time_t dayBefore = yesterday - SECS_PER_DAY;

  char msg[128];
  snprintf(msg, sizeof(msg), "RTC time %d-%d-%d at %02d:%02d:%02d",
           year(today), month(today), day(today),
           hour(today), minute(today), second(today));
  logger.log(BARO, DEBUG, msg);   // debug

  TextField::setTextDirty(txtDate, numDates);
  txtDate[eTODAY].print();

  char sDate[12];   // strlen("12/34") = 5
  snprintf(sDate, sizeof(sDate), "%d/%d", month(today), day(today));
  txtDate[eDATETODAY].print(sDate);   // "8/25"

  snprintf(sDate, sizeof(sDate), "%d/%d", month(yesterday), day(yesterday));
  txtDate[eYESTERDAY].print(sDate);

  snprintf(sDate, sizeof(sDate), "%d/%d", month(dayBefore), day(dayBefore));
  txtDate[eDAYBEFORE].print(sDate);
}

void drawGraph() {
  // check that RTC has been initialized, otherwise we cannot display a sensible graph
  if (timeStatus() == timeNotSet) {
    logger.log(BARO, WARNING, "!! No graph, real-time clock has not been set.");
    return;
  }

  // get today's date from the RTC (real time clock)
  time_t today   = now();
  time_t maxTime = nextMidnight(today);
  time_t minTime = maxTime - SECS_PER_DAY * 3;

  char msg[100], sDate[24];
  date.datetimeToString(sDate, sizeof(sDate), today);

  snprintf(msg, sizeof(msg), ". Right now is %d-%d-%d at %02d:%02d:%02d",
           year(today), month(today), day(today),
           hour(today), minute(today), second(today));
  logger.log(BARO, INFO, msg);   // debug
  snprintf(msg, sizeof(msg), ". Leftmost graph minTime = %d-%02d-%02d at %02d:%02d:%02d (x=%d)",
           year(minTime), month(minTime), day(minTime),
           hour(minTime), minute(minTime), second(minTime),
           xDay1);
  logger.log(BARO, INFO, msg);   // debug
  snprintf(msg, sizeof(msg), ". Rightmost graph maxTime = %d-%02d-%02d at %02d:%02d:%02d (x=%d)",
           year(maxTime), month(maxTime), day(maxTime),
           hour(maxTime), minute(maxTime), second(maxTime),
           xRight);
  logger.log(BARO, INFO, msg);   // debug

  float yTopPa = (gUnits == eMetric) ? fMaxPa : (fMaxHg * PASCALS_PER_INCHES_MERCURY);
  float yBotPa = (gUnits == eMetric) ? fMinPa : (fMinHg * PASCALS_PER_INCHES_MERCURY);

  logger.logFloat(BARO, INFO, ". Top of graph = %s Pa", yTopPa, 1);
  logger.logFloat(BARO, INFO, ". Bottom of graph = %s Pa", yBotPa, 1);
  logger.log(BARO, INFO, ". Saving %d bytes, %d readings",
             (int)sizeof(baroModel.pressureStack), maxReadings);

  // loop through entire saved array of pressure readings
  // each reading is one point, i.e., one pixel (we don't draw lines connecting the dots)
  for (int ii = lastIndex; ii >= 0; ii--) {
    if (baroModel.pressureStack[ii].pressure != 0) {
      // Y-axis:
      //    The data to plot is always 'float Pascals'
      //    but the graph's y-axis is either Pascals or inches-Hg, each with different scale
      //    so scale the data into the appropriate units on the y-axis
      int y1 = map(baroModel.pressureStack[ii].pressure, yBotPa, yTopPa, yBot, yTop);

      // X-axis:
      //    Scale from timestamps onto x-axis
      time_t t1 = baroModel.pressureStack[ii].time;
      //    Check the time range before calling map(), because its 32-bit math
      //    overflows on readings that are months away from the graph
      if (t1 < minTime) {
#ifdef SHOW_IGNORED_PRESSURE
        date.datetimeToString(sDate, sizeof(sDate), t1);
        snprintf(msg, sizeof(msg), "%d. Ignored: Date (%s) is off left edge of graph.", ii, sDate);
        logger.log(BARO, DEBUG, msg);   // debug
#endif
        continue;
      }
      if (t1 > maxTime) {
#ifdef SHOW_IGNORED_PRESSURE
        date.datetimeToString(sDate, sizeof(sDate), t1);
        snprintf(msg, sizeof(msg), "%d. Ignored: Date (%s) is off right edge of graph.", ii, sDate);
        logger.log(BARO, DEBUG, msg);   // debug
#endif
        continue;
      }

      //       map(value, fromLow,fromHigh, toLow,toHigh)
      int x1 = map(t1, minTime, maxTime, xDay1, xRight);

      // tft.drawPixel(x1, y1, cGRAPHCOLOR);    // single pixel dot (too tiny to see!)
      tft.fillCircle(x1, y1, 1, cGRAPHCOLOR);   // radius=1 circle (2 is too fat)
    }
  }
}

void adjustUnits() {
  if (gUnits == eMetric) {
    gUnits = eEnglish;
    logger.log(CONFIG, INFO, "Units changed to English: %d", gUnits);
  } else {
    gUnits = eMetric;
    logger.log(CONFIG, INFO, "Units changed to Metric: %d", gUnits);
  }
  saveConfigUnits();   // non-volatile storage
  startScreen();       // redraw everything in the new units
}

// ========== load/save config setting =========================
#define UNITS_CONFIG_FILE    CONFIG_FOLDER "/barogrph.cfg"
#define UNITS_CONFIG_VERSION "Barograph v01"

int loadConfigUnits() {
  SaveRestore config(UNITS_CONFIG_FILE, UNITS_CONFIG_VERSION);
  int tempUnitSetting = eEnglish;   // default to English units
  int result          = config.readConfig((byte *)&tempUnitSetting, sizeof(tempUnitSetting));

  if (result) {
    if ((tempUnitSetting == eEnglish) || (tempUnitSetting == eMetric)) {
      gUnits = tempUnitSetting;   // success, set english/metric units
    } else {
      gUnits = eEnglish;   // default to English units
      logger.log(CONFIG, ERROR, "Invalid english/metric setting read from non-volatile RAM: %d", tempUnitSetting);
      result = 0;   // error
    }
  } else {
    // do nothing: no config file is normal on first run, it'll be created later
  }

  logger.log(CONFIG, INFO, "Set english/metric units to: %d", gUnits);
  return result;
}

void saveConfigUnits() {
  SaveRestore config(UNITS_CONFIG_FILE, UNITS_CONFIG_VERSION);
  config.writeConfig((byte *)&gUnits, sizeof(gUnits));
}

// ----- console Serial port helper
void waitForSerial(int howLong) {
  // Adafruit Feather M4 Express takes awhile to restore its USB connection to the PC
  // and the operator takes awhile to restart the console (Tools > Serial Monitor)
  // so give them a few seconds for this to settle before sending messages to IDE
  elapsedSeconds waitSerialTimer;
  while (waitSerialTimer < (unsigned long)howLong) {
    if (Serial)
      break;
    else
      yield();
  }
}

void showActivityBar(int row, uint16_t foreground, uint16_t background) {
  static int addDotX = 10;   // current screen column, 0..319 pixels
  static int rmvDotX = 0;
  static int count   = 0;
  const int SCALEF   = 1024;   // how much to slow it down so it becomes visible

  count = (count + 1) % SCALEF;
  if (count == 0) {
    addDotX = (addDotX + 1) % gScreenWidth;    // advance
    rmvDotX = (rmvDotX + 1) % gScreenWidth;    // advance
    tft.drawPixel(addDotX, row, foreground);   // write new
    tft.drawPixel(rmvDotX, row, background);   // erase old
  }
}

//=========== setup ============================================
void setup() {

  // ----- init TFT backlight
  pinMode(TFT_BL, OUTPUT);
  analogWrite(TFT_BL, 255);   // set backlight to full brightness

  // ----- deselect barometer before using the SPI bus it shares with the display
  // On the Feather M4, this is the same pin as the little red LED, so don't use that LED
  pinMode(BMP_CS, OUTPUT);
  digitalWrite(BMP_CS, HIGH);

  // ----- init TFT display
  tft.begin();                  // initialize TFT display
  tft.setRotation(LANDSCAPE);   // 1=landscape (default is 0=portrait)
  clearScreen();                // note that "begin()" does not clear screen

  // ----- init touchscreen
  tsn.setScreenSize(tft.width(), tft.height());                                         // required
  tsn.setResistanceRange(X_MIN_OHMS, X_MAX_OHMS, Y_MIN_OHMS, Y_MAX_OHMS, XP_XM_OHMS);   // optional, for overriding defaults
  tsn.setThreshhold(START_TOUCH_PRESSURE, END_TOUCH_PRESSURE);                          // optional, for overriding defaults

  // ----- init Feather M4 onboard lights
  pixel.begin();
  pixel.clear();   // turn off NeoPixel

  // ----- announce ourselves
  startSplashScreen();

  // ----- init serial monitor (do not "Serial.print" or "logger.log" before this, it won't show up in console)
  Serial.begin(115200);           // init for debugging in the Arduino IDE
  waitForSerial(howLongToWait);   // wait for developer to connect debugging console

  // now that Serial is ready and connected (or we gave up)...
  logger.log(CONFIG, CONSOLE, BAROGRAPH_TITLE " " PROGRAM_VERSION " " HARDWARE_VERSION);   // Report our program name to console
  logger.log(CONFIG, CONSOLE, "Compiled " PROGRAM_COMPILED);                               // Report our compiled date
  logger.log(CONFIG, CONSOLE, __FILE__);                                                   // Report our source code file name
  logger.log(CONFIG, INFO, "NeoPixel initialized and turned off");

  // ----- init GPS, same as Griduino's model_gps.h
  GPS.begin(9600);   // 9600 NMEA is the default baud rate for Adafruit MTK GPS's
  delay(50);         // is delay really needed?

  logger.log(GPS_SETUP, INFO, "Set GPS baud rate to 57600: ");
  logger.log(GPS_SETUP, INFO, PMTK_SET_BAUD_57600);
  GPS.sendCommand(PMTK_SET_BAUD_57600);
  delay(50);
  GPS.begin(57600);
  delay(50);

  logger.log(GPS_SETUP, INFO, "Turn on RMC (recommended minimum) and GGA (fix data) including altitude: ");
  logger.log(GPS_SETUP, INFO, PMTK_SET_NMEA_OUTPUT_RMCGGA);
  GPS.sendCommand(PMTK_SET_NMEA_OUTPUT_RMCGGA);
  delay(50);

  logger.log(GPS_SETUP, INFO, "Set GPS 1 Hz update rate: ");
  logger.log(GPS_SETUP, INFO, PMTK_SET_NMEA_UPDATE_1HZ);
  GPS.sendCommand(PMTK_SET_NMEA_UPDATE_1HZ);   // 1 Hz
  // GPS.sendCommand(PMTK_SET_NMEA_UPDATE_200_MILLIHERTZ);   // Every 5 seconds
  delay(50);

  logger.log(GPS_SETUP, INFO, "Request to NOT send antenna status: ");
  logger.log(GPS_SETUP, INFO, PGCMD_NOANTENNA);
  GPS.sendCommand(PGCMD_NOANTENNA);   // this setting is saved in the GPS chip, so always send it
  delay(50);

  logger.log(GPS_SETUP, INFO, "Query GPS Firmware version: ");
  logger.log(GPS_SETUP, INFO, PMTK_Q_RELEASE);
  GPS.sendCommand(PMTK_Q_RELEASE);   // expected reply: $PMTK705,AXN_2.10...
  delay(50);

  // ----- report on our memory hogs
  char temp[200];
  logger.log(CONFIG, INFO, "Large resources:");
  snprintf(temp, sizeof(temp),
           ". baroModel.pressureStack[%d] uses %d bytes/entry = %d bytes total",
           maxReadings, sizeof(BaroReading), sizeof(baroModel.pressureStack));
  logger.log(CONFIG, INFO, temp);

  // ----- init RTC
  // Note: See the main() loop.
  //       The realtime clock is not available until after receiving a few NMEA sentences.

  // ----- restore barograph english/metric settings
  if (loadConfigUnits()) {
    logger.log(CONFIG, INFO, "Successfully loaded settings from non-volatile RAM");
  } else {
    logger.log(CONFIG, ERROR, "Failed to load settings, re-initializing config file");
    saveConfigUnits();
  }

  // ----- restore barometric pressure history
  if (baroModel.loadHistory()) {
    logger.log(CONFIG, INFO, "Successfully restored barometric pressure log");
    baroModel.dumpHistoryBaro();   // debug
  } else {
    logger.log(CONFIG, ERROR, "Failed to load barometric pressure log, re-initializing file");
    baroModel.saveHistory();
  }

  // ----- init BMP388 or BMP390 barometer
  if (baroModel.begin()) {
    // success
  } else {
    // failed to initialize sensor hardware
    clearScreen();
    tft.setCursor(0, 48);
    tft.setTextColor(cWARN);
    setFontSize(12);
    tft.println("Error!\n Unable to init\n  barometric sensor\n   check wiring");
    logger.log(BARO, ERROR, "Unable to init barometric sensor");
    delay(5000);
  }

// ----- run unit tests, if allowed by "#define RUN_UNIT_TESTS"
#ifdef RUN_UNIT_TESTS
  initTestStepValues();
  // initTestSineWave();
#endif

  // ----- all done with setup, show opening view screen
  delay(3000);   // milliseconds
  startScreen();
}

//=========== main work loop ===================================
// The key to elapsedMillis objects is they can be reset to zero at any time,
// and their value directly compared to a task's interval.
elapsedMillis displayClockTimer;   // timer to update time-of-day display (1 second)
elapsedMillis touchTimer;          // timer for touchscreen

time_t nextShowPressure = 0;   // timer to update displayed value (1 min), init to take a reading soon after startup
time_t nextSavePressure = 0;   // timer to log pressure reading (15 min)

const uint CLOCK_DISPLAY_INTERVAL = 1000;   // refresh clock display every 1 second (1,000 msec)

void loop() {

  // debug: count passes through loop() and report the average rate every few seconds
  // At top of loop, so it still counts passes that end early at the return after a GPS parse failure
  static int loopCount = 0;
  static elapsedMillis loopCountTimer;
  loopCount++;
  if (loopCountTimer >= 4000) {
    logger.log(SCREEN, DEBUG, "loop() passes per second = %d", loopCount / 4);   // debug
    loopCount      = 0;
    loopCountTimer = 0;
  }

  // -----------------------------------------------
  // loop:      Hardware tasks
  // -----------------------------------------------
  while (Serial1.available()) {   // loop to drain the GPS serial buffer
    GPS.read();                   // if you can, read the GPS serial port every millisecond
    if (GPS.newNMEAreceived()) {
      break;   // parse and save this sentence before reading the next one
    }
  }

  // Each pass through loop() does only one of the following tasks
  if (GPS.newNMEAreceived()) {
    logger.log(NMEA, INFO, GPS.lastNMEA());

    // sentence received -- verify checksum, parse it
    // GPS parsing: https://learn.adafruit.com/adafruit-ultimate-gps/parsed-data-output
    // In this barometer program, all we need is the RTC date and time, which is
    // sent from the GPS module to the Arduino as NMEA sentences.
    if (!GPS.parse(GPS.lastNMEA())) {
      // parsing failed -- restart main loop to wait for another sentence and other work
      // this also sets the newNMEAreceived() flag to false
      return;
    }
  }

  // look for the first "setTime()" to begin the datalogger
  else if (waitingForRTC && date.isDateValid(GPS.year, GPS.month, GPS.day)) {
    // found a transition from an unknown date -> correct date/time
    // assuming "class Adafruit_GPS" contains 2000-01-01 00:00 until
    // it receives an update via NMEA sentences
    // the next step (1 second timer) will actually set the clock
    waitingForRTC = false;

    char msg[128];   // debug
    snprintf(msg, sizeof(msg), "Received first valid GPS time: %d-%02d-%02d at %02d:%02d:%02d",
             GPS.year, GPS.month, GPS.day,
             GPS.hour, GPS.minute, GPS.seconds);
    logger.log(CONFIG, INFO, msg);   // debug
  }

  // every 1 second update the realtime clock
  else if (displayClockTimer > CLOCK_DISPLAY_INTERVAL) {
    displayClockTimer = 0;

    // update RTC from GPS
    if (date.isDateValid(GPS.year, GPS.month, GPS.day)) {

      setTime(GPS.hour, GPS.minute, GPS.seconds, GPS.day, GPS.month, GPS.year);
      // adjustTime(offset * SECS_PER_HOUR);  // todo - adjust to local time zone. for now, we only do GMT

      // if the clock was set backward, then the scheduled times are too far in the future
      // (allow an extra minute, so that ordinary small corrections don't cause extra readings)
      if (nextShowPressure > now() + 2 * SECS_PER_1MIN) {
        nextShowPressure = 0;
      }
      if (nextSavePressure > now() + SECS_PER_15MIN + SECS_PER_1MIN) {
        nextSavePressure = 0;
      }
    }

    // update display
    showTimeOfDay();
  }

  // -----------------------------------------------
  // loop:      Barometer tasks
  // -----------------------------------------------

  // every 1 minute read current pressure
  // synchronize on exactly 1-minute marks
  // so the user can more easily predict when the next update will occur
  else if (now() >= nextShowPressure) {
    nextShowPressure = date.nextOneMinuteMark(now());

    float pascals = baroModel.getBaroPressure();
    printPressure(pascals);
  }

  // every 15 minutes read barometric pressure and save it in nonvolatile RAM
  // log this pressure reading only if the time-of-day is correct and initialized
  // (test timeStatus here, not inside the block, so that waiting for the clock doesn't block the tasks below)
  else if (timeStatus() == timeSet && now() >= nextSavePressure) {
    time_t rightnow = now();
    baroModel.logPressure(rightnow);
    nextSavePressure = date.nextFifteenMinuteMark(rightnow);   // production
    // nextSavePressure = date.nextOneMinuteMark(rightnow);    // debug
  }

  // redraw the graph if requested, or when a new reading arrives in the pressure history
  else if (redrawGraph || baroModel.pressureStack[lastIndex].time != lastGraphedTime) {
    showReadings();
  }

  // -----------------------------------------------
  // loop:      User Interface tasks
  // -----------------------------------------------

  // if there's touchscreen input, handle it
  // this is last because it's ready to run nearly every pass, and must not hold up other tasks
  else if (touchTimer > 0) {   // check every millisecond
    touchTimer = 0;

    ScreenPoint screenLoc;
    if (tsn.newScreenTap(&screenLoc, tft.getRotation())) {

      adjustUnits();   // change between "inches mercury" and "millibars" units

#ifdef SHOW_TOUCH_TARGET
      // show where touched
      const int radius = 2;
      tft.fillCircle(screenLoc.x, screenLoc.y, radius, cTOUCHTARGET);
#endif
    }
  }

  // small activity bar crawls along bottom edge to give
  // a sense of how frequently the main loop is executing
  showActivityBar(tft.height() - 1, ILI9341_RED, cBACKGROUND);
}
