#pragma once   // Please format this file with clang before check-in to GitHub
/*
  File:     view_manager.h

  Software: Barry Hansen, K7BWH, barry@k7bwh.com, Seattle, WA
  Hardware: John Vanderbeck, KM7O, Seattle, WA

  Purpose:  Keep track of all the "view" screens and decide which one
            to show next. This is the "screen" part of the controller
            in our model-view-controller design.

            This file also has the alias names for all views (VIEW_INDEX),
            so that any file can ask for a view by name, such as
            viewMgr.showView(HELP_VIEW).

            The view manager's logic knows nothing about any particular screen.
            Griduino.ino tells it:
              1. the list of all view objects (in any order), and
              2. the order to cycle through screens, as two lists:
                 one for the "next view" arrow and one for the "settings" gear.

            The rule for both lists is the same:
              If the current view is in the list, go to the next one in the list.
              Otherwise, or at the end of the list, go to the "home" view.

            For example, to reorder or hide a screen, edit one line
            in the list in Griduino.ino. Nothing else needs to change.

            +--------------+     +--------------+     +--------------+
            |  Grid view   | --> | Compass view | --> |  Time view   | --> ...
            +--------------+     +--------------+     +--------------+
                   ^                                                      |
                   +------------------- end of list ---------------------+
*/

#include "logger.h"   // conditional printing to Serial port
#include "view.h"     // Base class for all views

// ========== extern ===========================================
extern Logger logger;    // Griduino.ino
extern Rect areaGear;    // Griduino.ino, touch area for "settings"
extern Rect areaArrow;   // Griduino.ino, touch area for "next screen"

// ========== alias names for all views ========================
// Every view has a unique screenID, which is one of these names.
// The order doesn't matter: the view manager looks up views by screenID.
// clang-format off
enum VIEW_INDEX {
  ALTIMETER_VIEW = 0,    // 0 altimeter
  BARO_VIEW,             // 1 barometer graph
  BATTERY_VIEW,          // 2 coin battery voltage
  CFG_AUDIO_TYPE,        // 3 audio output Morse/speech
  CFG_ANNOUNCEMENTS,     // 4 announce grid crossing 4/6 digit boundaries
  CFG_GPS,               // 5 gps/simulator
  CFG_GPS_RESET,         // 6 factory reset GPS
  CFG_NMEA,              // 7 GPS NMEA Sentences
  CFG_REBOOT,            // 8 confirm reboot
  CFG_REFORMAT,          // 9 reformat flash
  CFG_ROTATION,          // 10 screen rotation
  CFG_UNITS,             // 11 english/metric
  CFG_WATCHDOG,          // 12 watchdog timer
  EVENTS_VIEW,           // 13 Groundhog Day, Halloween, or other day-counting screen
  COMPASS_VIEW,          // 14 speedo + compass
  GRID_CROSSINGS_VIEW,   // 15 log of time in each grid
  GRID_VIEW,             // 16 <-- this is the primary navigation view
  HELP_VIEW,             // 17 hints at startup
  SAT_COUNT_VIEW,        // 18 number of satellites acquired
  SCREEN1_VIEW,          // 19 first bootup screen
  SPLASH_VIEW,           // 20 startup
  STATUS_VIEW,           // 21 size and scale of this grid
  TEN_MILE_ALERT_VIEW,   // 22 microwave rover view
  TIME_VIEW,             // 23
  CFG_VOLUME,            // 24
};
// clang-format on

// ========== class ViewManager ================================
class ViewManager {
public:
  // ---------- public interface ----------
  ViewManager(View *views[], int numViews,                  // every view object
              const int normalOrder[], int numNormal,       // order for the "next view" arrow
              const int settingsOrder[], int numSettings,   // order for the "settings" gear
              int homeID)                                   // where to go when nothing else applies
      : views(views), numViews(numViews),
        normalOrder(normalOrder), numNormal(numNormal),
        settingsOrder(settingsOrder), numSettings(numSettings),
        homeID(homeID), currentView(nullptr) {
  }

  View *current() {   // return a pointer to the view that "owns" the screen right now
    return currentView;
  }

  View *find(int viewID) {   // return a pointer to a view, given its a screenID, nullptr if not found
    for (int ii = 0; ii < numViews; ii++) {
      if (views[ii]->screenID == viewID) {
        return views[ii];
      }
    }
    return nullptr;
  }

  int settingsPosition(int viewID) {
    // return position of a settings view, 1..N, or 0 if not a settings view
    // The first item in 'settingsOrder' is where the gear enters settings from, not a settings view
    for (int ii = 1; ii < numSettings; ii++) {
      if (settingsOrder[ii] == viewID) {
        return ii;
      }
    }
    return 0;
  }

  int numSettingsViews() {   // return how many settings views there are, eg, for "3 of 11"
    return numSettings - 1;
  }

  void nextNormal() {   // operator requested the next NORMAL user view
    showView(nextInList(normalOrder, numNormal));
  }

  void nextSetting() {   // operator requested the next SETTINGS view
    showView(nextInList(settingsOrder, numSettings));
  }

  void refreshView() {   // redraw the current view from scratch, eg, after a setting changes
    currentView->startScreen();
    currentView->updateScreen();
  }

  bool handleTouch(Point touch) {   // return true=handled, false=caller uses its own default action
    if (currentView->onTouch(touch)) {
      return true;   // the view handled it
    }
    if (areaGear.contains(touch)) {
      nextSetting();   // advance to next settings view
      return true;
    }
    if (areaArrow.contains(touch)) {
      nextNormal();   // advance to next normal user view
      return true;
    }
    return false;
  }

  void showView(int viewID) {   // switch to a specific view, such as HELP_VIEW via a USB command
    View *pNext = find(viewID);
    if (pNext == nullptr) {
      logger.log(SCREEN, ERROR, "Requested view is not in the list: %d", viewID);
      pNext = find(homeID);   // default to main screen for errors
    }

    int fromID = (currentView) ? currentView->screenID : -1;
    logger.log(SCREEN, INFO, "ViewManager::showView() from %d to %d", fromID, pNext->screenID);

    if (pNext != currentView) {
      if (currentView) {
        currentView->endScreen();   // a goodbye-kiss to the departing view
      }
      currentView = pNext;

      // Every view has an initial setup to prepare its layout and static text
      // After initial setup the view can assume it "owns" the screen
      // and thereafter safely repaint only the parts that change
      currentView->startScreen();
      currentView->updateScreen();
    }
  }

protected:
  View **views;               // every view object, in any order
  const int numViews;         // number of items in 'views'
  const int *normalOrder;     // screenID's for the "next view" arrow, in order
  const int numNormal;        // number of items in 'normalOrder'
  const int *settingsOrder;   // screenID's for the "settings" gear, in order
  const int numSettings;      // number of items in 'settingsOrder'
  const int homeID;           // the primary navigation view
  View *currentView;          // the view that "owns" the screen right now

  int nextInList(const int list[], int numItems) {
    // If the current view is in the list, return the next one in the list.
    // Otherwise, or at the end of the list, return the home view.
    if (currentView) {
      for (int ii = 0; ii < numItems - 1; ii++) {
        if (list[ii] == currentView->screenID) {
          return list[ii + 1];
        }
      }
    }
    return homeID;
  }

};   // end class ViewManager

extern ViewManager viewMgr;   // Griduino.ino, the one and only view manager

// ========== View helpers that need the view manager ==========
// These are defined here, not in view.h, because they need the complete ViewManager class
inline void View::showProgressBar() {
  // draw marker for advancing through settings, eg, 3 of 11
  // our position comes from the order of 'settingsViewOrder' in Griduino.ino
  showProgressBar(viewMgr.settingsPosition(screenID), viewMgr.numSettingsViews());
}
