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
       The "checkpoint" values are exactly from logger.h and saved 
       automatically with each logger call.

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

#include <Arduino.h>
#include <Adafruit_SleepyDog.h>   // https://github.com/adafruit/Adafruit_SleepyDog

// ========== extern ===========================================
extern Logger logger;   // Griduino.ino

// ========== class Watchdog ==================================
class Watchdog {
private:
public:
  Watchdog() {}   // ctor

  void begin() {
    // todo
  }

// ========== demos ==========
void demoHang() {
  setCheckpoint(CHK_HANG_DEMO);
  Serial.println("Simulating a hang: busy loop forever without feeding the watchdog...");
  Serial.flush();
  volatile uint32_t spin = 0;
  while (true) {
    spin = spin + 1;   // never returns; WDT reboots us after wdtActualMs
  }
}

void demoBlock() {
  setCheckpoint(CHK_BLOCK_DEMO);
  Serial.print("Simulating a blocking call: delay(");
  Serial.print(wdtActualMs * 2);
  Serial.println(") without feeding...");
  Serial.flush();
  delay(wdtActualMs * 2);
  Serial.println("Still alive?! (watchdog is disabled)");
}

void demoLongJobDoneRight() {
  setCheckpoint(CHK_LONG_JOB_DEMO);
  const int steps = 30;
  Serial.print("Long job: 30 steps x 500 ms = 15 s, feeding the watchdog each step");
  for (int ii = 0; ii < steps; ii++) {
    delay(500);          // stand-in for writing one chunk of a file
    feedWatchdogNow();   // <-- the important part
    Serial.print('.');
  }
  Serial.println(" done, no reboot");
}

};   // end class Watchdog
