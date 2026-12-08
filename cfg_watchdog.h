#pragma once   // Please format this file with clang before check-in to GitHub
/*
   File:    cfg_watchdog.h

  Software: Barry Hansen, K7BWH, barry@k7bwh.com, Seattle, WA
  Hardware: John Vanderbeck, KM7O, Seattle, WA

  Purpose:  Show something about the watchdog timer history.
            

            +-------------------------------------------+
            | *          Watchdog History             > |... gyTitle
            |                                           |... yRow2 (unused)
            |     Last Reset:  Apr 26, 2021             |... yRow3
            |     Reset Count:   5                      |... yRow4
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

#include "constants.h"     // Griduino constants and colors
#include "logger.h"        // conditional printing to Serial port
#include "TextField.h"     // Optimize TFT display text for proportional fonts
#include "view.h"          // Base class for all views

// ========== extern ===========================================

extern void showDefaultTouchTargets();   // Griduino.ino
extern void selectNewView(int cmd);      // Griduino.ino
extern int goto_next_cfg;                // Griduino.ino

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
  const int yRow3 = yRow2 + half;
  const int yRow4 = yRow3 + space;
  const int yRow5 = yRow4 + space + half;
  const int yRow6 = yRow5 + space;
  const int yRow7 = 230;   // GMT date on bottom row, "230" will match other views

  const int labelX = 122;   // right-align labels, near their values
  const int valueX = 140;   // left-align values

  const int label2 = 100;
  const int value2 = 118;

  // ----- screen text
  // names for the array indexes, must be named in same order as array below
  enum txtIndex {
    TITLE = 0,
    LASTPROMPT,
    LASTDATE,
    COUNTPROMPT,
    COUNT,
    REASONPROMPT,
    REASON,
  };

// ----- static + dynamic screen text
// clang-format off
#define nWatchdogValues 7
  TextField txtValues[nWatchdogValues] = {
      {"Watchdog History",     -1, yRow1, cTITLE,  ALIGNCENTER, eFONTSMALLEST},   // [TITLE] view title, centered
      {"Last reset:",      labelX, yRow3, cLABEL,  ALIGNRIGHT,  eFONTSMALL},      // [LASTPROMPT]
      {"Apr 26, 2021",     valueX, yRow3, cVALUE,  ALIGNLEFT,   eFONTSMALL},      // [LASTDATE]
      {"Reset count:",     labelX, yRow4, cLABEL,  ALIGNRIGHT,  eFONTSMALL},      // [COUNTPROMPT]
      {"5",                valueX, yRow4, cVALUE,  ALIGNLEFT,   eFONTSMALL},      // [COUNT]
      {"Reset reason:",    label2, yRow5, cLABEL,  ALIGNRIGHT,  eFONTSMALL},      // [REASONPROMPT]
      {"Normal power up",  value2, yRow5, cVALUE,  ALIGNLEFT,   eFONTSMALL},      // [REASON]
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
  this->clearScreen(this->background);                 // clear screen
  txtValues[0].setBackground(this->background);        // set background for all TextFields in this view
  TextField::setTextDirty(txtValues, nStatusValues);   // make sure all fields get re-printed on screen change
  setFontSize(eFONTSMALL);

  drawAllIcons();              // draw gear (settings) and arrow (next screen)
  showDefaultTouchTargets();   // optionally draw box around default button-touch areas
  showMyTouchTargets(0, 0);    // no real buttons on this view
  showScreenBorder();          // optionally outline visible area
  showScreenCenterline();      // optionally draw visual alignment bar

  // ----- draw fields that have static text
  for (int ii = 0; ii < nStatusValues; ii++) {
      txtValues[ii].print();
  }

  updateScreen();   // update UI immediately, don't wait for the main loop to eventually get around to it
}

bool ViewCfgWatchdog::onTouch(Point touch) {
  logger.log(CONFIG, INFO, "->->-> Touched watchdog screen.");
  return false;   // true=handled, false=controller uses default action
}   // end onTouch()
