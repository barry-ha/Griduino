#pragma once   // Please format this file with clang before check-in to GitHub
/*
   File:    cfg_watchdog.h

  Software: Barry Hansen, K7BWH, barry@k7bwh.com, Seattle, WA
  Hardware: John Vanderbeck, KM7O, Seattle, WA

  Purpose:  Show something about the watchdog timer history.


            +-------------------------------------------+
            | *          Watchdog History             > |... gyTitle
            |                                           |... yRow2 (unused)
            |     Reset Count:  5                       |... yRow3
            |     Last Reset:   Apr 26, 2021            |... yRow4
            |     Reset Reason: Normal power up         |... yRow5
            |     Last checkpoint: File System          |... yRow6
            |  +=============+                          |
            |  |             |                          |
            |  |   Clear     |                          |
            |  |             |                          |
            |  +=============+                          |
            |                                           |
            | v1.16, Nov 16 2026                        |... yRow9
            +--------------:--:-------------------------+
                      labelX  valueX
*/

#include "constants.h"        // Griduino constants and colors
#include "logger.h"           // conditional printing to Serial port
#include "TextField.h"        // Optimize TFT display text for proportional fonts
#include "view.h"             // Base class for all views
#include "model_watchdog.h"   // *all* of our logic Watchdog timer

// ========== extern ===========================================
extern WatchdogTimer wdt;   // singleton of Griduino's watchdog timer (model_watchdog.h)

// ========== class ViewCfgWatchdog ==============================
class ViewCfgWatchdog : public View {
public:
  // ---------- public interface ----------
  // This derived class must implement the public interface:
  ViewCfgWatchdog(Adafruit_ILI9341 *vtft, int vid)   // ctor
      : View{vtft, vid} {
    background = cBACKGROUND;   // every view can have its own background color
  }
  void updateScreen();
  void startScreen();
  bool onTouch(Point touch) override;

protected:
  // ---------- local data for this derived class ----------
  // color scheme: see constants.h

  // ========== text screen layout ===================================

  // vertical placement of text rows
  const int space = 30;
  const int half  = space / 2;

  const int yRow1 = gyTitle;
  const int yRow2 = yRow1 + space;
  const int yRow3 = yRow2 + space;
  const int yRow4 = yRow3 + space;
  const int yRow5 = yRow4 + space;
  const int yRow6 = yRow5 + space;
  const int yRow7 = yRow6 + space;
  const int yRow9 = gScreenHeight - 10;   // "v1.16, Nov 16 2026"

  const int labelX = 122;   // right-align labels, near their values
  const int valueX = 140;   // left-align values

  const int label2 = 100;
  const int value2 = 118;

  // ----- screen text
  // names for the array indexes, must be named in same order as array below
  enum txtIndex {
    TITLE = 0,
    COUNTPROMPT,
    COUNT,
    LASTPROMPT,
    LASTDATE,
    REASONPROMPT,
    REASON,
    CHECKPOINTPROMPT,
    CHECKPOINT,
    TIMEPROMPT,
    TIME,
  };

  // ----- static + dynamic screen text
  // clang-format off
  static constexpr int nWatchdogValues = 12;   // same as #define but doesn't pollute namespace
  TextField txtValues[nWatchdogValues] = {
      {"Watchdog History",     -1, yRow1, cTITLE,  ALIGNCENTER, eFONTSMALLEST},   // [TITLE] view title, centered
      {"Reset count:",     labelX, yRow3, cLABEL,  ALIGNRIGHT,  eFONTSMALLEST},   // [COUNTPROMPT]
      {"N",                valueX, yRow3, cVALUE,  ALIGNLEFT,   eFONTSMALLEST},   // [COUNT]
      {"Last reset:",      labelX, yRow4, cLABEL,  ALIGNRIGHT,  eFONTSMALLEST},   // [LASTPROMPT]
      {"MMM dd, yyyy",     valueX, yRow4, cVALUE,  ALIGNLEFT,   eFONTSMALLEST},   // [LASTDATE]
      {"Reset reason:",    labelX, yRow5, cLABEL,  ALIGNRIGHT,  eFONTSMALLEST},   // [REASONPROMPT]
      {"Normal power up",  valueX, yRow5, cVALUE,  ALIGNLEFT,   eFONTSMALLEST},   // [REASON]
      {"Reset while in:",  labelX, yRow6, cLABEL,  ALIGNRIGHT,  eFONTSMALLEST},   // [CHECKPOINTPROMPT]
      {"To-do",            valueX, yRow6, cVALUE,  ALIGNLEFT,   eFONTSMALLEST},   // [CHECKPOINT]
      {"Watchdog:",        labelX, yRow7, cLABEL,  ALIGNRIGHT,  eFONTSMALLEST},   // [TIMEPROMPT]
      {"N seconds",        valueX, yRow7, cVALUE,  ALIGNLEFT,   eFONTSMALLEST},   // [TIME]
      {PROGRAM_VERDATE,        -1, yRow9, cFAINT,  ALIGNCENTER, eFONTSMALLEST},   // [COMPILED]
  };
  // clang-format on

};   // end class ViewCfgWatchdog

// ============== implement public interface ================
void ViewCfgWatchdog::updateScreen() {
  // called on every pass through main()

  // todo: read the actual watchdog history from backup RAM and update the screen text fields

}   // end updateScreen

void ViewCfgWatchdog::startScreen() {
  // called once each time this view becomes active
  logger.log(SCREEN, DEBUG, "ViewCfgWatchdog::startScreen()");
  this->clearScreen(this->background);                   // clear screen
  txtValues[0].setBackground(this->background);          // set background for all TextFields in this view
  TextField::setTextDirty(txtValues, nWatchdogValues);   // make sure all fields get re-printed on screen change
  setFontSize(eFONTSMALL);

  txtValues[COUNT].print(wdt.getBootCount());
  txtValues[REASON].print(wdt.getBootCauseName());

  uint32_t chk = wdt.getCheckpoint();
  txtValues[CHECKPOINT].print(wdt.checkpointName(chk));
  txtValues[CHECKPOINT].print(checkpointName(rec->checkpoint));   // todo:

  uint32_t bootPeriodMs = wdt.getBootPeriodMs();
  if (bootPeriodMs > 0) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%d seconds", bootPeriodMs / 1000);
    txtValues[TIME].print(buf);
  } else {
    txtValues[TIME].print("Stopped");
  }

  drawAllIcons();              // draw gear (settings) and arrow (next screen)
  showDefaultTouchTargets();   // optionally draw box around default button-touch areas
  showMyTouchTargets(0, 0);    // no real buttons on this view
  showScreenBorder();          // optionally outline visible area
  showScreenCenterline();      // optionally draw visual alignment bar

  // ----- draw fields that have static text
  for (int ii = 0; ii < nStatusValues; ii++) {
    txtValues[ii].print();
  }

  showProgressBar(7, NUM_SETTINGS_SCREENS);   // draw marker for advancing through settings

  updateScreen();   // update UI immediately, don't wait for the main loop to eventually get around to it
}

bool ViewCfgWatchdog::onTouch(Point touch) {
  logger.log(CONFIG, INFO, "->->-> Touched watchdog screen.");
  return false;   // true=handled, false=controller uses default action
}   // end onTouch()
