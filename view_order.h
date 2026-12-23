#pragma once   // Please format this file with clang before check-in to GitHub
/*
  File:     view_order.h

  Software: Barry Hansen, K7BWH, barry@k7bwh.com, Seattle, WA
  Hardware: John Vanderbeck, KM7O, Seattle, WA

  Purpose:  Which screens exist, and in what order they are shown.
            This file creates every view object, the lists that set the
            order for the "next view" arrow and the "settings" gear,
            and the one and only view manager.

            To reorder or hide a screen, edit one line in
            normalViewOrder[] or settingsViewOrder[] below.

  Caution:  This file defines global objects, so it is included
            exactly once, from Griduino.ino. Do not include it anywhere else,
            or the linker will report "multiple definition" errors.
            Other files use "view_manager.h" instead of "view_order.h"
*/

#include "view_manager.h"   // decides which view to show next
// The view classes are declared in the "view_xxx.h" and "cfg_xxx.h" files included by Griduino.ino

// ========== extern ===========================================
extern Adafruit_ILI9341 tft;   // Griduino.ino, every view draws on this display

// alias names for all views are in view_manager.h

// list of objects derived from "class View", in alphabetical order
// clang-format off
// vvv sort vvv
ViewAltimeter     altimeterView(&tft, ALTIMETER_VIEW);  // alphabetical order by class name
ViewBaro          baroView(&tft, BARO_VIEW);            // instantiate derived classes
ViewBattery       batteryView(&tft, BATTERY_VIEW);
ViewCfgAudioType  cfgAudioType(&tft, CFG_AUDIO_TYPE);
ViewCfgCrossing   cfgAnnouncements(&tft, CFG_ANNOUNCEMENTS);
ViewCfgGPS        cfgGPS(&tft, CFG_GPS);
ViewCfgGpsReset   cfgGpsReset(&tft, CFG_GPS_RESET);
ViewCfgNMEA       cfgNMEA(&tft, CFG_NMEA);
ViewCfgReboot     cfgReboot(&tft, CFG_REBOOT);
ViewCfgReformat   cfgReformat(&tft, CFG_REFORMAT);
ViewCfgRotation   cfgRotation(&tft, CFG_ROTATION);
ViewCfgUnits      cfgUnits(&tft, CFG_UNITS);
ViewCfgWatchdog   cfgWatchdog(&tft, CFG_WATCHDOG);
ViewEvents        eventsView(&tft, EVENTS_VIEW);
ViewGridCompass   compassView(&tft, COMPASS_VIEW);
ViewGridCrossings gridCrossingsView(&tft, GRID_CROSSINGS_VIEW);
ViewGridMain      gridView(&tft, GRID_VIEW);            // <-- this is the primary navigation view
ViewHelp          helpView(&tft, HELP_VIEW);
ViewSatCount      satCountView(&tft, SAT_COUNT_VIEW);
ViewScreen1       screen1View(&tft, SCREEN1_VIEW);      // show animated splash screen at startup
ViewSplash        splashView(&tft, SPLASH_VIEW);        // (unused) replaced by animated logo in screen1View
ViewStatus        statusView(&tft, STATUS_VIEW);
ViewTenMileAlert  tenMileAlertView(&tft, TEN_MILE_ALERT_VIEW);
ViewTime          timeView(&tft, TIME_VIEW);
ViewVolume        volumeView(&tft, CFG_VOLUME);
// clang-format on

// list of all views for the view manager, in any order
// clang-format off
View *allViews[] = {
    &altimeterView,      &baroView,          &batteryView,
    &cfgAudioType,       &cfgAnnouncements,  &cfgGPS,
    &cfgGpsReset,        &cfgNMEA,           &cfgReboot,
    &cfgReformat,        &cfgRotation,       &cfgUnits,
    &cfgWatchdog,        &eventsView,        &compassView,
    &gridCrossingsView,  &gridView,          &helpView,
    &satCountView,       &screen1View,       &splashView,
    &statusView,         &tenMileAlertView,  &timeView,
    &volumeView,
};

// order of NORMAL user views, for the "next view" arrow
// If the current view is in this list, go to the next one. Otherwise, or at the end, go to GRID_VIEW.
const int normalViewOrder[] = {
    SCREEN1_VIEW,          // first bootup screen, then help screen
    HELP_VIEW,             // (SPLASH_VIEW is not listed: simplify startup, now that animated logo shows version number)
    GRID_VIEW,             // <-- this is the primary navigation view
    COMPASS_VIEW,
    TIME_VIEW,
    SAT_COUNT_VIEW,
    BARO_VIEW,
    ALTIMETER_VIEW,
    STATUS_VIEW,
    BATTERY_VIEW,
    TEN_MILE_ALERT_VIEW,   // end of list, return to GRID_VIEW
    // not listed: GRID_CROSSINGS_VIEW (not ready for prime time), EVENTS_VIEW (nobody uses it)
};

// order of SETTINGS views, for the "settings" gear
// From any normal view, the gear goes to the first settings view. At the end, it returns to GRID_VIEW.
// Each settings view shows its position in this list as a progress bar, eg, "3 of 11"
const int settingsViewOrder[] = {
    CFG_VOLUME,            // 1 first settings view
    CFG_AUDIO_TYPE,        // 2
    CFG_ANNOUNCEMENTS,     // 3
    CFG_GPS,               // 4
    CFG_NMEA,              // 5
    CFG_UNITS,             // 6
    CFG_WATCHDOG,          // 7
    CFG_ROTATION,          // 8
    CFG_GPS_RESET,         // 9
    CFG_REBOOT,            // 10
    CFG_REFORMAT,          // 11 at end of settings views, return to normal view
};
// clang-format on

ViewManager viewMgr(allViews, sizeof(allViews) / sizeof(allViews[0]),
                    normalViewOrder, sizeof(normalViewOrder) / sizeof(normalViewOrder[0]),
                    settingsViewOrder, sizeof(settingsViewOrder) / sizeof(settingsViewOrder[0]),
                    GRID_VIEW);   // home view
