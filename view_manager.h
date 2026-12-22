#pragma once   // Please format this file with clang before check-in to GitHub
/*
  File:     view_manager.h

  Software: Barry Hansen, K7BWH, barry@k7bwh.com, Seattle, WA
  Hardware: John Vanderbeck, KM7O, Seattle, WA

  Purpose:  Keep track of all the "view" screens and decide which one
            to show next. This is the "screen" part of the controller
            in our model-view-controller design.

            The view manager knows nothing about any particular screen.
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
extern Logger logger;   // Griduino.ino

// ========== class ViewManager ================================
class ViewManager {
public:
  // ---------- public interface ----------
  ViewManager(View *views[], int numViews,                       // every view object
              const int normalOrder[], int numNormal,            // order for the "next view" arrow
              const int settingsOrder[], int numSettings,        // order for the "settings" gear
              int homeID)                                        // where to go when nothing else applies
      : views(views), numViews(numViews),
        normalOrder(normalOrder), numNormal(numNormal),
        settingsOrder(settingsOrder), numSettings(numSettings),
        homeID(homeID), currentView(nullptr) {
  }

  View *current() {   // return a pointer to the view that "owns" the screen right now
    return currentView;
  }

  void setCurrent(View *pView) {
    // Temporary: some code still assigns the global 'pView' directly,
    // so call this right after each such assignment (see setup() in Griduino.ino).
    // Do not call it from selectNewView(): a view may switch views from inside
    // its startScreen(), before 'pView' is updated, which would point us back
    // at the old view and loop forever.
    // Todo - remove this when all callers use the view manager.
    currentView = pView;
  }

  View *find(int viewID) {   // return a pointer to a view, given its a screenID, nullptr if not found
    for (int ii = 0; ii < numViews; ii++) {
      if (views[ii]->screenID == viewID) {
        return views[ii];
      }
    }
    return nullptr;
  }

  void nextNormal() {   // operator requested the next NORMAL user view
    showView(nextInList(normalOrder, numNormal));
  }

  void nextSetting() {   // operator requested the next SETTINGS view
    showView(nextInList(settingsOrder, numSettings));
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
