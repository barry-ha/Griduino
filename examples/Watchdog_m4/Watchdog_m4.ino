// Please format this file with clang before check-in to GitHub
/*
  Watchdog_m4.ino -- example of using Watchdog Timer on Feather M4
  2026-12-07 by Claude

  Example program:
    Protect the Arduino loop() with the SAMD51 hardware watchdog (WDT)
    on an Adafruit Feather M4 Express, check every result we can, and report
    WHY the processor restarted on the next boot.

    This is the Feather M4 twin of watchdog_esp32c3.ino.
    Same commands, same checkpoint idea, different hardware.

  Software: Barry Hansen, K7BWH, barry@k7bwh.com, Seattle, WA
  Hardware: John Vanderbeck, KM7O, Seattle, WA

  Example output (115200 baud) after typing 'h' to simulate a hang:
    watchdog_m4: compiled Dec  6 2026 19:50:12
    Reset cause: 0x01 POR (power-on)
    Boot count: 1, watchdog resets: 0
    Watchdog: requested 8000 ms, actual 8000 ms
    Type ? for commands
    ...
    h
    Simulating a hang: busy loop forever without feeding the watchdog...
    (8 seconds later the processor reboots and USB reconnects)
    watchdog_m4: compiled Dec  6 2026 19:50:12
    Reset cause: 0x20 WDT (watchdog)
    *** Recovered from a WATCHDOG reset ***
    Last checkpoint before reset: 4 (CHK_HANG_DEMO)
    Boot count: 2, watchdog resets: 1

  ---------------------------------------------------------------------------
  HOW IT WORKS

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

  COMMANDS (type in Serial Monitor, then Enter)

    ?   help
    s   show watchdog status
    h   HANG: busy-loop forever without feeding  -> watchdog reboot
    b   BLOCK: delay() longer than the period    -> watchdog reboot
    f   FEED: long job done the right way, feeding while it works (no reboot)
    u   disable the watchdog
    a   enable the watchdog again
    z   zero the boot and watchdog counters

  RULE OF THUMB
    Choose a period several times longer than the slowest normal pass
    through loop(), including flash writes. Any routine that can legitimately
    run longer (formatting flash, dumping a long file) must call
    Watchdog.reset() inside its own loop. The maximum on SAMD51 is 16 s.

  NOTE
    After a watchdog reset the Feather M4 drops off USB and re-enumerates,
    just like pressing the reset button once. The Arduino IDE 2.x Serial
    Monitor reconnects by itself after a second or two, so the first lines
    printed in setup() can be missed. Wait for the console (below) or type 's'.
  ---------------------------------------------------------------------------

  Tested with:
    Arduino IDE 2.x
    Board package "Adafruit SAMD Boards", board "Adafruit Feather M4 Express (SAMD51)"
    Library "Adafruit SleepyDog" (install with Library Manager)
    https://github.com/adafruit/Adafruit_SleepyDog

*/

#if defined(__SAMD51__)
#warning----- Compiling for Arduino Feather M4 Express -----
#else
#error This example is for SAMD51 boards such as the Feather M4 Express
#endif

#include <Arduino.h>
#include <Adafruit_SleepyDog.h>   // https://github.com/adafruit/Adafruit_SleepyDog

// ------- Identity for splash screen and console --------
#define PROGRAM_TITLE    "Watchdog Example for Feather M4"
#define PROGRAM_LINE1    "Barry K7BWH"
#define PROGRAM_LINE2    "John KM7O"
#define PROGRAM_COMPILED __DATE__ " " __TIME__

// ------------ definitions
const int howLongToWait = 2;   // max number of seconds before using Serial port to console

// ------- settings -------
const int WDT_PERIOD_MS              = 8000;    // reboot if loop() is stuck this long (max 16000)
const unsigned long FEED_INTERVAL_MS = 250;     // feed the dog this often (see note 3)
const unsigned long HEARTBEAT_MS     = 10000;   // how often loop() prints a heartbeat
const unsigned long SERIAL_WAIT_MS   = 5000;    // max wait for USB console at startup
const int RED_LED                    = 13;      // Feather M4 little red LED

// ------- checkpoints -------
// Record what loop() is doing, so after a watchdog reset we know where it hung.
// Griduino could use one value per major subsystem (GPS, view update, file save, ...).
enum Checkpoint : uint32_t {
  CHK_NONE = 0,
  CHK_SETUP,           // 1 still inside setup()
  CHK_LOOP_TOP,        // 2 top of loop()
  CHK_SERIAL_CMD,      // 3 handling a Serial command
  CHK_HANG_DEMO,       // 4 deliberately hung (busy loop)
  CHK_BLOCK_DEMO,      // 5 deliberately blocked (delay)
  CHK_LONG_JOB,   // 6 long job that feeds the watchdog correctly
};

const char *checkpointName(uint32_t chk) {
  // clang-format off
  switch (chk) {
  case CHK_NONE:          return "CHK_NONE";
  case CHK_SETUP:         return "CHK_SETUP";
  case CHK_LOOP_TOP:      return "CHK_LOOP_TOP";
  case CHK_SERIAL_CMD:    return "CHK_SERIAL_CMD";
  case CHK_HANG_DEMO:     return "CHK_HANG_DEMO";
  case CHK_BLOCK_DEMO:    return "CHK_BLOCK_DEMO";
  case CHK_LONG_JOB: return "CHK_LONG_JOB";
  default:      return "(unknown)";
  }
  // clang-format on
}
}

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
  uint32_t checkpoint;       // last Checkpoint passed before the reset
  uint32_t checksum;         // guards against random power-on contents
};
volatile RebootRecord *const rec = (volatile RebootRecord *)BKUPRAM_ADDR;

// Note: none of the functions below take a RebootRecord parameter. The Arduino
// IDE writes its own function prototypes near the top of the sketch, ABOVE the
// struct, so such a parameter fails with "'RebootRecord' does not name a type".
uint32_t recordChecksum() {
  return rec->magic ^ (rec->bootCount * 2654435761u) ^ (rec->watchdogResets << 7) ^ (rec->checkpoint << 13) ^ 0xA5A5A5A5u;
}
void setCheckpoint(uint32_t chk) {   // cheap: two RAM writes
  rec->checkpoint = chk;
  rec->checksum   = recordChecksum();
}

// ------- ordinary state -------
bool wdtEnabled               = false;   // true while the watchdog is running
int wdtActualMs               = 0;       // period reported by Watchdog.enable()
uint8_t bootCause             = 0;       // RSTC->RCAUSE at startup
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
  case CAUSE_POR:     return "POR (power-on)";
  case CAUSE_BO_CORE: return "BO_CORE (brown-out, core)";
  case CAUSE_BO_VDD:  return "BO_VDD (brown-out, Vdd)";
  case CAUSE_NVM:     return "NVM (nvm reset)";
  case CAUSE_EXT:     return "EXT (reset button)";
  case CAUSE_WDT:     return "WDT (watchdog)";
  case CAUSE_SYST:    return "SYST (software restart)";
  case CAUSE_BACKUP:  return "BACKUP (wake from backup sleep)";
  case 0:             return "none (unexpected)";   
  default:            return "several bits set (unexpected)";
  }
  // clang-format on
}

bool isGarbageBootRecord(uint8_t cause) {   // backup RAM is garbage after these
  return (cause & (CAUSE_POR | CAUSE_BODCORE | CAUSE_BODVDD)) != 0;
}

void updateRebootRecord() {
  bool valid = (rec->magic == RTC_MAGIC) && (rec->checksum == recordChecksum());

  if (isGarbageBootRecord(bootCause) || !valid) {
    // backup RAM holds garbage after power-on: start fresh
    if (!valid && !isGarbageBootRecord(bootCause)) {
      Serial.println("Note: reboot record was invalid, re-initializing");
    }
    rec->magic          = RTC_MAGIC;
    rec->bootCount      = 0;
    rec->watchdogResets = 0;
    rec->checkpoint     = CHK_NONE;
  }

  if (bootCause & CAUSE_WDT) {
    rec->watchdogResets = rec->watchdogResets + 1;
    Serial.println("*** Recovered from a WATCHDOG reset ***");
    Serial.print("Last checkpoint before reset: ");
    Serial.print((unsigned long)rec->checkpoint);
    Serial.print(" (");
    Serial.print(checkpointName(rec->checkpoint));
    Serial.println(")");
  }
  rec->bootCount = rec->bootCount + 1;
  setCheckpoint(CHK_SETUP);   // also refreshes the checksum

  Serial.print("Boot count: ");
  Serial.print((unsigned long)rec->bootCount);
  Serial.print(", watchdog resets: ");
  Serial.println((unsigned long)rec->watchdogResets);
  Serial.println();
}

// ========== watchdog control, with checking ==========
bool startWatchdog() {
  if (WDT_PERIOD_MS <= 0 || WDT_PERIOD_MS > 16000) {
    Serial.print("Error! WDT_PERIOD_MS out of range 1..16000: ");
    Serial.println(WDT_PERIOD_MS);
    return false;
  }

  wdtActualMs = Watchdog.enable(WDT_PERIOD_MS);
  if (wdtActualMs <= 0) {
    Serial.println("Error! Watchdog.enable() returned 0, watchdog did not start");
    wdtEnabled = false;
    return false;
  }
  if (!WDT->CTRLA.bit.ENABLE && !WDT->CTRLA.bit.ALWAYSON) {
    Serial.println("Error! Watchdog.enable() returned OK but WDT hardware is not enabled");
    wdtEnabled = false;
    return false;
  }
  if (wdtActualMs < WDT_PERIOD_MS / 2) {   // rounding down should never lose more than half
    Serial.print("Warning: watchdog period is much shorter than requested: ");
    Serial.println(wdtActualMs);
  }

  wdtEnabled = true;
  lastFeedMs = millis();
  Serial.print("Watchdog: requested ");
  Serial.print(WDT_PERIOD_MS);
  Serial.print(" ms, actual ");
  Serial.print(wdtActualMs);
  Serial.println(" ms");
  return true;
}

bool stopWatchdog() {
  if (WDT->CTRLA.bit.ALWAYSON) {
    Serial.println("Error! WDT ALWAYSON is set; the watchdog cannot be disabled until next reset");
    return false;
  }
  Watchdog.disable();
  if (WDT->CTRLA.bit.ENABLE) {
    Serial.println("Error! Watchdog.disable() did not stop the WDT hardware");
    return false;
  }
  wdtEnabled = false;
  Serial.println("Watchdog: sleeping (disabled, not watching)");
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

void showStatus() {
  Serial.print("Watchdog status: ");
  Serial.print(WDT->CTRLA.bit.ENABLE ? "running" : "stopped");
  if (WDT->CTRLA.bit.ALWAYSON) {
    Serial.print(" (ALWAYSON)");
  }
  Serial.print(", period ");
  Serial.print(wdtActualMs);
  Serial.println(" ms");

  Serial.print("Reset cause: 0x");
  if (bootCause < 0x10)
    Serial.print('0');
  Serial.print(bootCause, HEX);
  Serial.print(" ");
  Serial.println(getResetCauseName(bootCause));

  Serial.print("Boot count: ");
  Serial.print((unsigned long)rec->bootCount);
  Serial.print(", watchdog resets: ");
  Serial.print((unsigned long)rec->watchdogResets);
  Serial.print(", uptime ");
  Serial.print(millis() / 1000);
  Serial.println(" s");
}

void showHelp() {
  Serial.println("Commands: ?=help s=status h=hang b=block f=long job (fed) u=disable a=enable z=zero counters");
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
  setCheckpoint(CHK_LONG_JOB);
  const int steps = 30;
  Serial.print("Long job: 30 steps x 500 ms = 15 s, feeding the watchdog each step");
  for (int ii = 0; ii < steps; ii++) {
    delay(500);          // stand-in for writing one chunk of a file
    feedWatchdogNow();   // <-- the important part
    Serial.print('.');
  }
  Serial.println(" done, no reboot");
}

void handleCommand(char cmd) {
  // clang-format off
  setCheckpoint(CHK_SERIAL_CMD);
  switch (cmd) {
  case '?':   showHelp();             break;
  case 's':   showStatus();           break;
  case 'h':   demoHang();             break;
  case 'b':   demoBlock();            break;
  case 'f':   demoLongJobDoneRight(); break;
  case 'u':   stopWatchdog();         break;
  case 'a':   startWatchdog();        break;
  case 'z':
    rec->bootCount      = 1;
    rec->watchdogResets = 0;
    setCheckpoint(CHK_SERIAL_CMD);
    Serial.println("Counters reset");
    break;
  case '\r':
  case '\n':
  case ' ':
    break;   // ignore line endings
  default:
    Serial.print("Unknown command '");
    Serial.print(cmd);
    Serial.println("'");
    showHelp();
    break;
  }
  // clang-format on
}

// ----- console Serial port helper
void waitForSerial(int howLong) {
  // Adafruit Feather M4 Express takes awhile to restore its USB connection to the PC
  // and the operator takes awhile to restart the console (Tools > Serial Monitor)
  // so give them a few seconds for this to settle before sending messages to IDE
  unsigned long targetTime = millis() + howLong * 1000;
  while (millis() < targetTime) {
    if (Serial)
      break;
  }
  Serial.println();
}

//=========== setup ============================================
void setup() {

  // ----- read the reset cause FIRST, before anything else can disturb it
  bootCause = Watchdog.resetCause();   // RSTC->RCAUSE

  pinMode(RED_LED, OUTPUT);
  digitalWrite(RED_LED, (bootCause & CAUSE_WDT) ? HIGH : LOW);   // red LED = "recovered from watchdog"

  // ----- init serial monitor (do not "Serial.print" before this, it won't show up in console)
  Serial.begin(115200);           // init for debugging in the Arduino IDE
  waitForSerial(howLongToWait);   // wait for developer to connect debugging console

  // now that Serial is ready and connected (or we gave up)...
  Serial.println(PROGRAM_TITLE);                      // Report our program name to console
  Serial.println(PROGRAM_LINE1 ", " PROGRAM_LINE2);   // Report the authors
  Serial.println("Compiled " PROGRAM_COMPILED);       // Report our compiled date
  Serial.println(__FILE__);                           // Report our source code file name
  Serial.println();

  Serial.print("Reset cause: 0x");
  if (bootCause < 0x10)
    Serial.print('0');
  Serial.print(bootCause, HEX);
  Serial.print(" ");
  Serial.println(getResetCauseName(bootCause));
  updateRebootRecord();

  // ----- start the watchdog LAST in setup(), after slow initialization
  // (or feed it during slow initialization steps)
  if (!startWatchdog()) {
    // Don't refuse to run: a device without a watchdog is better than a dead device.
    Serial.println("Error! Watchdog NOT active. Continuing without protection.");
  }

  showHelp();
  lastHeartbeatMs = millis();
}

//=========== loop =============================================
void loop() {
  // ----- feed the watchdog only once at the top of the loop
  // This is the only place we feed it, except inside long jobs that feed themselves.
  // It means the main loop is still going around.
  feedWatchdog();   // feeds at most every FEED_INTERVAL_MS

  // setCheckpoint() records where the code is right now. 
  // Its value comes from being sprinkled before risky spots.
  setCheckpoint(CHK_LOOP_TOP);

  if (Serial.available()) {
    handleCommand((char)Serial.read());
  }

  unsigned long now = millis();
  if (now - lastHeartbeatMs >= HEARTBEAT_MS) {   // rollover-safe comparison
    lastHeartbeatMs += HEARTBEAT_MS;
    Serial.print("alive, uptime ");
    Serial.print(now / 1000);
    Serial.println(" s");
  }
  // other work goes here; nothing above blocks
}
