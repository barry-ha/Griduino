#pragma once   // Please format this file with clang before check-in to GitHub
/*
  File:     model_watchdog.h

  Software: Barry Hansen, K7BWH, barry@k7bwh.com, Seattle, WA
  Hardware: John Vanderbeck, KM7O, Seattle, WA

  Purpose:  Encapsulates Griduino's logic for the SAMD51 watchdog timer.

  HOW IT WORKS

    0. Griduino keeps track of the last checkpoint passed and saves it in backup RAM.
       If the watchdog timer resets the processor, we read that checkpoint
       on the next boot to see where it hung.
       The "checkpoint" values are recorded in the controller, ie, each step in loop()

    1. The SAMD51 WDT counts a 1.024 kHz clock. If the program does not
       "clear" it before the period runs out, the chip resets.
       Adafruit_SleepyDog does the register work:
         Watchdog.enable(ms)   start it, returns the ACTUAL period in ms
         Watchdog.reset()      feed it
         Watchdog.disable()    stop it
         Watchdog.resetCause() the RSTC->RCAUSE register: why we booted

    2. The period is a power of two clock cycles: 8, 16, ... 8192 or 16384
       cycles (about 8 ms to 16 s). SleepyDog rounds your request DOWN to
       the nearest one, so always use the value enable() returns.
       Anything 16000 ms or more becomes the maximum, about 16 seconds.

    3. Watchdog.reset() waits for the previous "clear" to cross into the
       slow 1 kHz clock domain, which can take a few milliseconds. Calling
       it on every pass through a fast loop() would slow the loop down.
       So we feed it on a timer, every FEED_INTERVAL_MS (250 ms here),
       which is plenty for an 8-second period.
       Feeding the dog is slow; set checkpoint is fast so use it often.

    4. The SAMD51 has 8 KB of "backup RAM" at address 0x47000000 that the
       startup code never clears. It keeps its contents through a watchdog
       or reset-button reset but holds garbage after power-on. A magic
       number and a checksum tell us which. We use it to count boots and
       watchdog resets, and to remember the last "checkpoint" loop() passed
       before it hung, without wearing out flash memory.

    5. Unlike the ESP32, SleepyDog functions do not return error codes.
       The checks available are:
         - enable() returns 0 if it could not start the watchdog
         - WDT->CTRLA.bit.ENABLE tells us if the hardware really is running
         - WDT->CTRLA.bit.ALWAYSON means a fuse forces it on (cannot disable)
         - RCAUSE should have exactly one known bit set

    6. "feeding" is separate from "checkpointing". They do different jobs.
       feedWatchdog() is called from one place, the top of loop().
       It means "the main loop is still going round".
       It has an internal timer (every 250 ms on the M4) to avoid slowdown.

       setCheckpoint() records where the code is right now.
       Its value comes from being sprinkled before risky spots, such as a GPS read,
       a TFT redraw or a flash save. After a watchdog reset, the checkpoint tells
       you which spot hung.
       setCheckpoint() is done at each major step in loop() and before any risky operation.
       It is fast, so it can be done often.

  RULE OF THUMB
    Choose a period several times longer than the slowest normal pass
    through loop(), including flash writes. Any routine that can legitimately
    run longer (formatting flash, dumping a long file) must call
    Watchdog.reset() inside its own loop. The maximum on SAMD51 is 16 s.

*/
#if defined(__SAMD51__)
// No warning, this code supports SAMD51.
// todo: elif defined(ARDUINO_ARCH_ESP32)
#else
#error This example is for SAMD51 boards such as the Feather M4 Express
#endif

#include "logger.h"               // conditional printing to Serial port
#include <Adafruit_SleepyDog.h>   // https://github.com/adafruit/Adafruit_SleepyDog

// ------- checkpoints -------
// Record what loop() is doing, so after a watchdog reset we know where it hung.
// Griduino could use one value per major subsystem (GPS, view update, file save, ...).
enum Checkpoint : uint32_t {
  CHK_NONE = 0,   // 0 unused
  CHK_SETUP,      // 1
  CHK_SPLASH,
  CHK_GPS_READ,
  CHK_NMEA_RCVED,
  CHK_PARSE_NMEA,
  CHK_WAITING_RTC,
  CHK_UPDATE_RTC,
  CHK_SAVING_SATELLITES,
  CHK_SENDING_RTC,
  CHK_SAVE_BARO,
  CHK_PROCESS_GPS,
  CHK_SAY_NO_SIG,
  CHK_NEW_GRID,
  CHK_SAY_GRID4,
  CHK_SAY_GRID6,
  CHK_SAVING_BREADCRUMB,
  CHK_GPS_FIX,
  CHK_CHECKING_BATTERY,
  CHK_AUTO_LOG_TIMER,
  CHK_UPDATE_SCREEN,
  CHK_CONSOLE_IN,
  CHK_CRAWLER,
  CHK_UNIT_TEST,
  CHK_TOUCHSCRN,
  CHK_HANG_DEMO,
  CHK_BLOCK_DEMO,
  CHK_LONG_JOB,
  numCheckpoints,   // number of checkpoints defined above
};

// ========== class WatchdogTimer ==================================
class WatchdogTimer {
private:
// ------- state that survives a reset (but not a power cycle) -------
// Lives in SAMD51 backup RAM, which the C startup code does not touch.
#ifndef BKUPRAM_ADDR
#define BKUPRAM_ADDR (0x47000000u)   // SAMD51 datasheet, memory map
#endif
  const uint32_t RTC_MAGIC = 0x57444F47;   // "WDOG"
  struct RebootRecord {
    uint32_t magic;            // == RTC_MAGIC when the contents are valid
    uint32_t bootCount;        // boots since last power-on (or 'z' command)
    uint32_t watchdogResets;   // watchdog restarts since last power-on
    uint32_t checkpoint;       // current active program's Checkpoint passed (in case of reset)
    uint32_t checksum;         // guards against random power-on contents
  };
  volatile RebootRecord *const rec = (volatile RebootRecord *)BKUPRAM_ADDR;

  // Note: none of the functions below take a RebootRecord parameter. The Arduino
  // IDE writes its own function prototypes near the top of the sketch, ABOVE the
  // struct, so such a parameter fails with "'RebootRecord' does not name a type".
  uint32_t recordChecksum() {
    return rec->magic ^ (rec->bootCount * 2654435761u) ^ (rec->watchdogResets << 7) ^ (rec->checkpoint << 13) ^ 0xA5A5A5A5u;
  }

  // ------- ordinary state -------
  bool wdtEnabled               = false;      // true while the watchdog is running
  int wdtActualMs               = 0;          // period reported by Watchdog.enable()
  uint8_t bootCause             = 0;          // RSTC->RCAUSE at startup
  uint32_t bootCheckpoint       = CHK_NONE;   // at previous reset, checkpoint at startup
  unsigned long lastFeedMs      = 0;
  unsigned long lastHeartbeatMs = 0;

  // ========== reset cause ==========
  // RSTC->RCAUSE bits on SAMD51 (datasheet section "RSTC - Reset Controller")
  static constexpr uint8_t CAUSE_POR     = 0x01;   // power-on reset
  static constexpr uint8_t CAUSE_BO_CORE = 0x02;   // brown-out, core supply
  static constexpr uint8_t CAUSE_BO_VDD  = 0x04;   // brown-out, VDD supply
  static constexpr uint8_t CAUSE_NVM     = 0x08;   // NVM reset
  static constexpr uint8_t CAUSE_EXT     = 0x10;   // reset pin (Feather reset button)
  static constexpr uint8_t CAUSE_WDT     = 0x20;   // watchdog
  static constexpr uint8_t CAUSE_SYST    = 0x40;   // software: NVIC_SystemReset()
  static constexpr uint8_t CAUSE_BACKUP  = 0x80;   // wake from backup sleep mode

  const char *getResetCauseName(uint8_t cause) {
    // clang-format off
    switch (cause) {
      case CAUSE_POR:     return "Power up";          // POR
      case CAUSE_BO_CORE: return "Brown-out, core";   // BO_CORE 
      case CAUSE_BO_VDD:  return "Brown-out, Vdd";    // BO_VDD
      case CAUSE_NVM:     return "NVM reset";         // NVM
      case CAUSE_EXT:     return "Reset button";      // EXT
      case CAUSE_WDT:     return "Watchdog";          // WDT
      case CAUSE_SYST:    return "Software restart";  // SYST
      case CAUSE_BACKUP:  return "Wake from sleep)";  // BACKUP
      case 0:             return "Unexpected 0";      // 
      default:            return "several bits set (unexpected)"; //
    }
    // clang-format on
  }

  // ------- settings -------
  const int WDT_PERIOD_MS              = 8000;   // reboot if loop() is stuck this long (max 16000)
  const unsigned long FEED_INTERVAL_MS = 250;    // feed the dog this often (see note 3)

  const char *checkpointName(uint32_t chk) {
    // clang-format off
    switch (chk) {
    //        Screen allows 14 char:   "--------------"
    case CHK_NONE:              return "0 (unexpected)";
    case CHK_SETUP:             return "CHK_SETUP";
    case CHK_SPLASH:            return "CHK_SPLASH";
    case CHK_GPS_READ:          return "CHK_GPS_READ";
    case CHK_NMEA_RCVED:        return "CHK_NMEA_RCVED";
    case CHK_PARSE_NMEA:        return "CHK_PARSE_NMEA";
    case CHK_UPDATE_RTC:        return "CHK_UPDATE_RTC";
    case CHK_SENDING_RTC:       return "CHK_SEND_RTC";
    case CHK_SAVE_BARO:         return "CHK_SAVE_BARO";
    case CHK_PROCESS_GPS:       return "CHK_PROCESS_GPS";
    case CHK_SAY_NO_SIG:        return "CHK_SAY_NO_SIG";
    case CHK_NEW_GRID:          return "CHK_NEW_GRID";
    case CHK_SAY_GRID4:         return "CHK_SAY_GRID4";
    case CHK_SAY_GRID6:         return "CHK_SAY_GRID6";
    case CHK_SAVING_BREADCRUMB: return "CHK_SV_BREADCR";
    case CHK_GPS_FIX:           return "CHK_GPS_FIX";
    case CHK_CHECKING_BATTERY:  return "CHK_CHECK_BATT";
    case CHK_AUTO_LOG_TIMER:    return "CHK_AUTO_LOG";
    case CHK_UPDATE_SCREEN:     return "CHK_UPDATE_SCRN";
    case CHK_CONSOLE_IN:        return "CHK_CONSOLE_IN";
    case CHK_CRAWLER:           return "CHK_CRAWLER";
    case CHK_UNIT_TEST:         return "CHK_UNIT_TEST";
    case CHK_TOUCHSCRN:         return "CHK_TOUCHSCRN";
    case CHK_HANG_DEMO:         return "CHK_HANG_DEMO";
    case CHK_BLOCK_DEMO:        return "CHK_BLOCK_DEMO";
    case CHK_LONG_JOB:          return "CHK_LONG_JOB";
    default:
      static char buf[32];
      snprintf(buf, sizeof(buf), "%lu (unknown)", (unsigned long)chk);
      return buf;
    }
    // clang-format on
  }

  bool isGarbageBootRecord(uint8_t cause) {   // backup RAM is garbage after these
    return (cause & (CAUSE_POR | CAUSE_BO_CORE | CAUSE_BO_VDD)) != 0;
  }

  void updateRebootRecord() {
    bool valid = (rec->magic == RTC_MAGIC) && (rec->checksum == recordChecksum());

    if (isGarbageBootRecord(bootCause) || !valid) {
      // after power-on, backup RAM holds garbage: start fresh
      if (!valid && !isGarbageBootRecord(bootCause)) {
        logger.log(WATCHD, WARNING, "Note: reboot record was invalid, re-initializing");
      }
      rec->magic          = RTC_MAGIC;
      rec->bootCount      = 0;
      rec->watchdogResets = 0;
      rec->checkpoint     = CHK_NONE;
    }

    if (bootCause & CAUSE_WDT) {
      rec->watchdogResets = rec->watchdogResets + 1;
      logger.log(WATCHD, ERROR, "*** Recovered from a WATCHDOG reset ***");
      logger.log(WATCHD, ERROR, "Reset count: %d", getBootCount());
      logger.log(WATCHD, ERROR, "Reset reason: %s", getBootCauseName());
      logger.log(WATCHD, ERROR, "Reset while in: %s", getBootCheckpointName());
    }
    rec->bootCount = rec->bootCount + 1;
    setCheckpoint(CHK_SETUP);   // also refreshes RebootRecord checksum
  }

public:
  WatchdogTimer() {}   // ctor

  void begin() {
    // todo
  }

  void setCheckpoint(uint32_t chk) {   // cheap: two RAM writes
    rec->checkpoint = chk;
    rec->checksum   = recordChecksum();
  }

  // read the cpu watchdog's reset cause FIRST, before anything else can disturb it
  // should be called in the first line of setup()
  void readBootCause() {
    bootCause      = Watchdog.resetCause();                                       // save RSTC->RCAUSE
    bootCheckpoint = rec->checkpoint;                                             // save checkpoint at previous reset
    bootCheckpoint = constrain(bootCheckpoint, CHK_NONE, (numCheckpoints - 1));   // sanity check, turn garbage into CHK_NONE
    updateRebootRecord();
  }

  // ========== watchdog control, with checking ==========
  bool startWatchdog() {
    if (WDT_PERIOD_MS <= 0 || WDT_PERIOD_MS > 16000) {
      logger.log(WATCHD, ERROR, "WDT_PERIOD_MS out of range 1..16000: %d", WDT_PERIOD_MS);
      return false;
    }

    wdtActualMs = Watchdog.enable(WDT_PERIOD_MS);
    if (wdtActualMs <= 0) {
      logger.log(WATCHD, ERROR, "Watchdog.enable() returned 0, watchdog did not start");
      wdtEnabled = false;
      return false;
    }
    if (!WDT->CTRLA.bit.ENABLE && !WDT->CTRLA.bit.ALWAYSON) {
      logger.log(WATCHD, ERROR, "Watchdog.enable() returned OK but WDT hardware is not enabled");
      wdtEnabled = false;
      return false;
    }
    if (wdtActualMs < WDT_PERIOD_MS / 2) {   // rounding down should never lose more than half
      logger.log(WATCHD, WARNING, "Warning: watchdog period is much shorter than requested: %d", wdtActualMs);
    }

    wdtEnabled = true;
    lastFeedMs = millis();  // start the feed timer
    logger.log(WATCHD, INFO, "Watchdog requested %d ms, actual %d ms", WDT_PERIOD_MS, wdtActualMs);
    return true;
  }

  bool stopWatchdog() {
    if (WDT->CTRLA.bit.ALWAYSON) {
      logger.log(WATCHD, ERROR, "Control bit WDT ALWAYSON is set; the watchdog cannot be disabled until next reset");
      return false;
    }
    Watchdog.disable();
    if (WDT->CTRLA.bit.ENABLE) {
      logger.log(WATCHD, ERROR, "Watchdog.disable() did not stop the WDT hardware");
      return false;
    }
    wdtEnabled = false;
    logger.log(WATCHD, WARNING, "Watchdog sleeping (disabled, not watching)");
    return true;
  }

  // Feed the dog, but no more often than FEED_INTERVAL_MS (see note 3).
  void feedWatchdog() {
    if (!wdtEnabled) {
      return;
    }
    unsigned long now = millis();
    if (now - lastFeedMs >= FEED_INTERVAL_MS) {   // rollover-safe comparison
      lastFeedMs = now;
      Watchdog.reset();
    }
  }

  // Feed right now, regardless of the timer. Use inside long jobs.
  void feedWatchdogNow() {
    if (wdtEnabled) {
      Watchdog.reset();
      lastFeedMs = millis();
    }
  }

  // ========== status reporting ==========
  // used by cfg_watchdog.h to show the watchdog status on the screen
  uint32_t getBootCount() {
    return rec->bootCount;
  }

  const char *getBootCauseName() {
    return getResetCauseName(this->bootCause);
  }

  uint32_t getBootPeriodMs() {
    return wdtActualMs;
  }

  const char *getBootCheckpointName() {
    if (isGarbageBootRecord(this->bootCause)) {
      return "Power up";
    }
    if (0 <= bootCheckpoint && bootCheckpoint < numCheckpoints) {
      return checkpointName(bootCheckpoint);
    } else {
      return "Unknown checkpoint";
    }
  }

  // ========== demos ==========
  void demoHang() {
    setCheckpoint(CHK_HANG_DEMO);
    logger.log(WATCHD, WARNING, "Simulating a hang: busy loop forever without feeding the watchdog...");
    logger.log(WATCHD, WARNING, "Type 'go' to break loop and continue");
    Serial.flush();

    while (true) {
      delay(20);
      if (Serial.available()) {
        while (Serial.available()) {
          Serial.read();   // discard input, we don't care what they typed, assume 'go'
        }
        break;   // break out of the busy loop and continue
      }
    }
  }

  void demoBlock() {
    setCheckpoint(CHK_BLOCK_DEMO);
    logger.log(WATCHD, WARNING, "Simulating a blocking call: delay(%d) without feeding", wdtActualMs * 2);
    delay(wdtActualMs * 2);
    logger.log(WATCHD, ERROR, "Still alive?! (watchdog is disabled)");
  }

  void demoLongJobDoneRight() {
    setCheckpoint(CHK_LONG_JOB);
    const int steps = 30;
    logger.log(WATCHD, WARNING, "Long job: 30 steps x 500 ms = 15 s, feeding the watchdog each step");
    for (int ii = 0; ii < steps; ii++) {
      delay(500);          // stand-in for writing one chunk of a file
      feedWatchdogNow();   // <-- the important part
      Serial.print('.');
    }
    logger.log(WATCHD, INFO, " done, no reboot");
  }

};   // end class WatchdogTimer
