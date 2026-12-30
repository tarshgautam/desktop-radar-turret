/*
 * ╔══════════════════════════════════════════════════════════════╗
 * ║       DESKTOP RADAR TURRET — v2.0  (MEGA EDITION)            ║
 * ║                                                              ║
 * ║  HARDWARE:                                                   ║
 * ║    Arduino MEGA 2560                                         ║
 * ║    2x SG90 Servo  (Pan + Tilt)                               ║
 * ║    HC-SR04 Ultrasonic                                        ║
 * ║    Laser Emitter Module                                      ║
 * ║    4x RGB LEDs in parallel  → Base ring glow                 ║
 * ║    2x Dual-Colour LEDs      → Barrel accent light            ║
 * ║    Active Buzzer                                             ║
 * ║    Sound Sensor Module                                       ║
 * ║    Touch / Tap Sensor       → Manual mode toggle             ║
 * ║                                                              ║
 * ║  MODES:                                                      ║
 * ║    DEFENSIVE  — slow sweep, calm blue breathe                ║
 * ║    OFFENSIVE  — fast lock, red hyperventilate, laser LIVE    ║
 * ║                                                              ║
 * ║  AUTO-SWITCHING:                                             ║
 * ║    Target detected     → instantly enters OFFENSIVE          ║
 * ║    Target gone 5 s     → returns to DEFENSIVE                ║
 * ║    Manual touch toggle → overrides at any time               ║
 * ╚══════════════════════════════════════════════════════════════╝
 *
 *  ─── PIN MAP (Arduino MEGA) ────────────────────────────────────
 *
 *  SERVOS
 *    Pin  2  →  Pan Servo  (PWM)
 *    Pin  3  →  Tilt Servo (PWM)
 *
 *  ULTRASONIC (HC-SR04)
 *    Pin 22  →  TRIG
 *    Pin 23  →  ECHO
 *
 *  LASER
 *    Pin 24  →  Laser Module Signal
 *
 *  ACTIVE BUZZER
 *    Pin 25  →  Buzzer +
 *
 *  BASE RGB RING  (4 × RGB LEDs wired in PARALLEL — see wiring guide)
 *    Pin  4  →  RGB_R  (PWM)   [all 4 Red legs → 1 resistor → Pin 4]
 *    Pin  5  →  RGB_G  (PWM)   [all 4 Green legs → 1 resistor → Pin 5]
 *    Pin  6  →  RGB_B  (PWM)   [all 4 Blue legs → 1 resistor → Pin 6]
 *    All 4 common cathodes → GND
 *
 *  BARREL DUAL-COLOUR LEDs  (accent lights on barrel)
 *    Pin  7  →  DUAL_A  (colour A of dual LED 1 — e.g. Red)
 *    Pin  8  →  DUAL_B  (colour B of dual LED 1 — e.g. Green)
 *    Pin  9  →  DUAL_C  (colour A of dual LED 2)
 *    Pin 10  →  DUAL_D  (colour B of dual LED 2)
 *
 *  SENSORS
 *    Pin 26  →  Touch Sensor OUT (manual toggle)
 *    Pin 27  →  Sound Sensor DO  (digital out — triggers on loud noise)
 *    A0      →  Sound Sensor AO  (analog level — optional fine tuning)
 *
 * ───────────────────────────────────────────────────────────────
 *  RESISTOR VALUES (per colour leg, shared across all 4 LEDs):
 *    Red   → 100 Ω  (forward V ≈ 2.0 V)
 *    Green → 68 Ω   (forward V ≈ 3.2 V)
 *    Blue  → 68 Ω   (forward V ≈ 3.2 V)
 *  Formula: R = (5V − Vf) / (20mA × N_leds)
 *  N=4 LEDs in parallel, target 15mA per LED
 * ───────────────────────────────────────────────────────────────
 */

#include <Servo.h>

// ═══════════════════════════════════════════════
//  PIN DEFINITIONS
// ═══════════════════════════════════════════════
#define PIN_PAN          2
#define PIN_TILT         3
#define PIN_RGB_R        4
#define PIN_RGB_G        5
#define PIN_RGB_B        6
#define PIN_DUAL_A       7     // Barrel LED 1, colour A
#define PIN_DUAL_B       8     // Barrel LED 1, colour B
#define PIN_DUAL_C       9     // Barrel LED 2, colour A
#define PIN_DUAL_D      10     // Barrel LED 2, colour B
#define PIN_TRIG        22
#define PIN_ECHO        23
#define PIN_LASER       24
#define PIN_BUZZER      25
#define PIN_TOUCH       26
#define PIN_SOUND_DO    27
#define PIN_SOUND_AO    A0

// ═══════════════════════════════════════════════
//  TUNABLE PARAMETERS — ADJUST FOR YOUR DESK
// ═══════════════════════════════════════════════
#define TILT_CENTRE         82    // degrees — raise/lower until barrel is level
#define PAN_MIN              5    // degrees — left hard stop
#define PAN_MAX            175    // degrees — right hard stop

// Scan speeds (ms per degree tick)
#define SWEEP_DELAY_DEF     30    // Defensive slow crawl
#define SWEEP_DELAY_OFF     10    // Offensive rapid sweep (before lock)
#define SWEEP_STEP           1    // Degrees per step

// Detection thresholds
#define DIST_OFFENSIVE      40    // cm — triggers Offensive mode
#define DIST_DEFENSIVE      20    // cm — extra-close panic range
#define SOUND_ANALOG_THRESH 600   // 0–1023 on A0; raise if false triggers
#define AUTO_RETURN_MS    5000    // ms — return to Defensive after target gone

// Breathing effect timing
#define BREATH_SLOW_PERIOD  3000  // ms — full slow breath cycle in Defensive
#define BREATH_FAST_PERIOD   350  // ms — frantic hyperventilation at close range
#define BREATH_MIN_VAL        12  // dimmest point of breath
#define BREATH_MAX_VAL       255  // brightest point of breath

// Buzzer tones
#define TONE_SCAN          1200
#define TONE_LOCK          3400
#define TONE_BOOT_NOTE_1   800
#define TONE_BOOT_NOTE_2  1400
#define TONE_BOOT_NOTE_3  2200

// ═══════════════════════════════════════════════
//  COLOUR PALETTE  (R, G, B) — kept minimal
//  Using only Blue→Purple→Red palette
//  so colour shifts feel intentional
// ═══════════════════════════════════════════════
struct Colour { uint8_t r, g, b; };

const Colour COL_DEFENSIVE = {  0,  0, 220 };   // Deep blue  — calm
const Colour COL_WAKING    = { 80,  0, 180 };   // Blue-purple — transitioning
const Colour COL_TRACKING  = {180,  0,  80 };   // Magenta-red — hunting
const Colour COL_LOCKED    = {255,  0,   0 };   // Full red    — target locked
const Colour COL_ALERT     = {255, 80,   0 };   // Orange      — sound alert
const Colour COL_BLACK     = {  0,  0,   0 };

// ═══════════════════════════════════════════════
//  STATE MACHINES
// ═══════════════════════════════════════════════
enum SystemMode   { DEFENSIVE, OFFENSIVE };
enum OffState     { OFF_SWEEPING, OFF_LOCKED };

SystemMode  sysMode   = DEFENSIVE;
OffState    offState  = OFF_SWEEPING;

// ═══════════════════════════════════════════════
//  GLOBALS
// ═══════════════════════════════════════════════
Servo panServo;
Servo tiltServo;

int  panAngle          = 90;
int  sweepDir          = 1;
int  lockedAngle       = 90;

// Breathing engine
float breathPhase      = 0.0;   // 0.0 → TWO_PI
float breathSpeed      = 0.0;   // radians per ms
unsigned long lastBreathTick = 0;

// Timing
unsigned long targetLostAt    = 0;
unsigned long lastBuzzTick     = 0;
unsigned long lastScanBeep     = 0;
unsigned long barrelFlipTick   = 0;

// Interrupt flag
volatile bool touchPending = false;

// ═══════════════════════════════════════════════
//  INTERRUPT
// ═══════════════════════════════════════════════
void ISR_Touch() { touchPending = true; }

// ═══════════════════════════════════════════════
//  SETUP
// ═══════════════════════════════════════════════
void setup() {
  Serial.begin(9600);
  Serial.println(F("[ RADAR TURRET v2.0 BOOT ]"));

  panServo.attach(PIN_PAN);
  tiltServo.attach(PIN_TILT);
  tiltServo.write(TILT_CENTRE);
  panServo.write(90);

  // Output pins
  uint8_t outPins[] = {
    PIN_RGB_R, PIN_RGB_G, PIN_RGB_B,
    PIN_DUAL_A, PIN_DUAL_B, PIN_DUAL_C, PIN_DUAL_D,
    PIN_LASER, PIN_BUZZER
  };
  for (uint8_t p : outPins) pinMode(p, OUTPUT);

  // Input pins
  pinMode(PIN_TRIG,     OUTPUT);
  pinMode(PIN_ECHO,     INPUT);
  pinMode(PIN_TOUCH,    INPUT_PULLUP);
  pinMode(PIN_SOUND_DO, INPUT);

  attachInterrupt(digitalPinToInterrupt(PIN_TOUCH), ISR_Touch, FALLING);

  bootSequence();
  enterDefensive();
}

// ═══════════════════════════════════════════════
//  MAIN LOOP
// ═══════════════════════════════════════════════
void loop() {

  // ── Manual override ─────────────────────────
  if (touchPending) {
    touchPending = false;
    delay(40);
    manualToggle();
  }

  // ── Sensor reads ────────────────────────────
  long dist     = getDistance();
  bool soundHit = (digitalRead(PIN_SOUND_DO) == LOW) ||
                  (analogRead(PIN_SOUND_AO)  > SOUND_ANALOG_THRESH);

  // ── Auto mode logic ──────────────────────────
  autoModeUpdate(dist, soundHit);

  // ── Run active mode ──────────────────────────
  if (sysMode == DEFENSIVE) {
    runDefensive(dist, soundHit);
  } else {
    runOffensive(dist);
  }

  // ── Breathing engine runs every loop ────────
  tickBreath();
}

// ═══════════════════════════════════════════════
//  AUTO MODE SWITCHING
// ═══════════════════════════════════════════════
void autoModeUpdate(long dist, bool soundHit) {
  bool targetSeen = (dist > 0 && dist < DIST_OFFENSIVE);

  if (sysMode == DEFENSIVE) {
    if (targetSeen || soundHit) {
      // Auto-escalate to Offensive
      Serial.println(F("[AUTO] Target/sound → OFFENSIVE"));
      enterOffensive();
    }
  } else { // OFFENSIVE
    if (!targetSeen) {
      if (targetLostAt == 0) {
        targetLostAt = millis();
      } else if (millis() - targetLostAt > AUTO_RETURN_MS) {
        Serial.println(F("[AUTO] Target gone → DEFENSIVE"));
        enterDefensive();
      }
    } else {
      targetLostAt = 0; // reset timer while target visible
    }
  }
}

// ═══════════════════════════════════════════════
//  ENTER / EXIT MODES
// ═══════════════════════════════════════════════
void enterDefensive() {
  Serial.println(F(">> DEFENSIVE MODE"));
  sysMode      = DEFENSIVE;
  targetLostAt = 0;
  offState     = OFF_SWEEPING;

  digitalWrite(PIN_LASER, LOW);
  noTone(PIN_BUZZER);

  // Park and centre
  tiltServo.write(TILT_CENTRE);
  smoothPanTo(90, 3);

  // Start slow blue breath
  setBreathColour(COL_DEFENSIVE);
  breathSpeed = TWO_PI / BREATH_SLOW_PERIOD;  // full cycle per SLOW_PERIOD ms

  // Barrel LEDs — both off in defensive idle
  setBarrel(false, false);
}

void enterOffensive() {
  Serial.println(F(">> OFFENSIVE MODE"));
  sysMode    = OFFENSIVE;
  offState   = OFF_SWEEPING;
  targetLostAt = 0;

  // Shift to hunting colour immediately — breath will follow
  setBreathColour(COL_TRACKING);
  breathSpeed = TWO_PI / BREATH_FAST_PERIOD;

  // Quick alarm chirp
  tone(PIN_BUZZER, TONE_LOCK, 80);
}

void manualToggle() {
  Serial.println(F("[MANUAL] Touch toggle"));
  if (sysMode == DEFENSIVE) {
    enterOffensive();
  } else {
    enterDefensive();
  }
}

// ═══════════════════════════════════════════════
//  DEFENSIVE BEHAVIOUR
// ═══════════════════════════════════════════════
// Note: autoModeUpdate() escalates to Offensive before this runs
// if a target is detected, so here we only handle idle scan logic.

void runDefensive(long dist, bool soundHit) {
  // Slow scan in intervals
  static unsigned long lastSweepTick = 0;
  if (millis() - lastSweepTick > SWEEP_DELAY_DEF) {
    lastSweepTick = millis();
    panAngle += sweepDir * SWEEP_STEP;
    if (panAngle >= PAN_MAX) { panAngle = PAN_MAX; sweepDir = -1; }
    if (panAngle <= PAN_MIN) { panAngle = PAN_MIN; sweepDir =  1; }
    panServo.write(panAngle);
  }

  // Occasional low scan tick on buzzer (radar ping feel)
  if (millis() - lastScanBeep > 2200) {
    lastScanBeep = millis();
    tone(PIN_BUZZER, TONE_SCAN, 25);
  }
}

// ═══════════════════════════════════════════════
//  OFFENSIVE BEHAVIOUR
// ═══════════════════════════════════════════════
void runOffensive(long dist) {
  bool targetVisible = (dist > 0 && dist < DIST_OFFENSIVE);

  if (offState == OFF_SWEEPING) {
    // Fast sweep until target found
    setBreathColour(COL_TRACKING);
    breathSpeed = TWO_PI / BREATH_FAST_PERIOD;
    setBarrel(true, false);  // only one barrel LED on — scanning pulse

    static unsigned long lastFastTick = 0;
    if (millis() - lastFastTick > SWEEP_DELAY_OFF) {
      lastFastTick = millis();
      panAngle += sweepDir * SWEEP_STEP;
      if (panAngle >= PAN_MAX) { panAngle = PAN_MAX; sweepDir = -1; }
      if (panAngle <= PAN_MIN) { panAngle = PAN_MIN; sweepDir =  1; }
      panServo.write(panAngle);
    }

    if (targetVisible) {
      lockedAngle = panAngle;
      offState    = OFF_LOCKED;
      Serial.print(F("  LOCKED @ ")); Serial.print(lockedAngle);
      Serial.print(F("°  dist=")); Serial.print(dist); Serial.println(F("cm"));
      tone(PIN_BUZZER, TONE_LOCK, 120);
    }

  } else { // OFF_LOCKED
    // Hold on target
    panServo.write(lockedAngle);
    digitalWrite(PIN_LASER, HIGH);
    setBarrel(true, true);   // both barrel LEDs blazing

    // Hyperventilate — extra close → even faster breath
    float period = (dist < DIST_DEFENSIVE)
                   ? BREATH_FAST_PERIOD * 0.5
                   : BREATH_FAST_PERIOD;
    breathSpeed = TWO_PI / period;
    setBreathColour(COL_LOCKED);

    // Rapid alarm beep
    if (millis() - lastBuzzTick > 160) {
      lastBuzzTick = millis();
      tone(PIN_BUZZER, TONE_LOCK, 55);
    }

    // If target drifts, resume sweep to re-acquire
    if (!targetVisible) {
      offState = OFF_SWEEPING;
      digitalWrite(PIN_LASER, LOW);
    }
  }
}

// ═══════════════════════════════════════════════
//  BREATHING ENGINE
// ═══════════════════════════════════════════════
// Colours are set by mode functions above.
// This engine just animates the brightness envelope.

Colour breathTarget = { 0, 0, 220 };   // set by setBreathColour()

void setBreathColour(Colour c) { breathTarget = c; }

void tickBreath() {
  unsigned long now = millis();
  unsigned long dt  = now - lastBreathTick;
  if (dt == 0) return;
  lastBreathTick = now;

  // Advance phase
  breathPhase += breathSpeed * dt;
  if (breathPhase > TWO_PI) breathPhase -= TWO_PI;

  // Sine envelope: 0 → 1
  float envelope = (sin(breathPhase - HALF_PI) + 1.0) * 0.5;

  // Map to BREATH_MIN → BREATH_MAX range
  float brightness = BREATH_MIN_VAL + envelope * (BREATH_MAX_VAL - BREATH_MIN_VAL);

  uint8_t r = (uint8_t)(breathTarget.r * brightness / 255.0);
  uint8_t g = (uint8_t)(breathTarget.g * brightness / 255.0);
  uint8_t b = (uint8_t)(breathTarget.b * brightness / 255.0);

  analogWrite(PIN_RGB_R, r);
  analogWrite(PIN_RGB_G, g);
  analogWrite(PIN_RGB_B, b);
}

// ═══════════════════════════════════════════════
//  BARREL DUAL-COLOUR LED CONTROL
//  LEDs wired: A=first colour, B=second colour
//  In idle: off. Scanning: pulse A only.
//  Locked: both A and B on.
// ═══════════════════════════════════════════════
void setBarrel(bool colA, bool colB) {
  // Flip barrel LEDs in sync with buzzer for locked strobe
  static bool strobeState = false;
  if (offState == OFF_LOCKED) {
    if (millis() - barrelFlipTick > 100) {
      barrelFlipTick = millis();
      strobeState    = !strobeState;
    }
    digitalWrite(PIN_DUAL_A, strobeState ? HIGH : LOW);
    digitalWrite(PIN_DUAL_B, strobeState ? LOW  : HIGH);
    digitalWrite(PIN_DUAL_C, strobeState ? HIGH : LOW);
    digitalWrite(PIN_DUAL_D, strobeState ? LOW  : HIGH);
  } else {
    digitalWrite(PIN_DUAL_A, colA ? HIGH : LOW);
    digitalWrite(PIN_DUAL_B, LOW);
    digitalWrite(PIN_DUAL_C, colA ? HIGH : LOW);
    digitalWrite(PIN_DUAL_D, LOW);
  }
}

// ═══════════════════════════════════════════════
//  ULTRASONIC
// ═══════════════════════════════════════════════
long getDistance() {
  digitalWrite(PIN_TRIG, LOW);  delayMicroseconds(2);
  digitalWrite(PIN_TRIG, HIGH); delayMicroseconds(10);
  digitalWrite(PIN_TRIG, LOW);

  long dur = pulseIn(PIN_ECHO, HIGH, 30000UL);
  if (dur == 0) return -1;
  return dur * 0.034 / 2;
}

// ═══════════════════════════════════════════════
//  SMOOTH PAN  (non-blocking helper)
// ═══════════════════════════════════════════════
void smoothPanTo(int target, int stepDelay) {
  int dir = (target > panAngle) ? 1 : -1;
  while (panAngle != target) {
    panAngle += dir;
    panServo.write(panAngle);
    delay(stepDelay);
  }
}

// ═══════════════════════════════════════════════
//  DIRECT RGB WRITE (non-breathing)
// ═══════════════════════════════════════════════
void setRGB(uint8_t r, uint8_t g, uint8_t b) {
  analogWrite(PIN_RGB_R, r);
  analogWrite(PIN_RGB_G, g);
  analogWrite(PIN_RGB_B, b);
}

// ═══════════════════════════════════════════════
//  BOOT SEQUENCE
// ═══════════════════════════════════════════════
void bootSequence() {
  Serial.println(F("  Running boot sequence..."));

  // Servo self-test
  tiltServo.write(TILT_CENTRE);
  panServo.write(PAN_MIN);  delay(500);
  panServo.write(PAN_MAX);  delay(500);
  panServo.write(90);       delay(300);
  panAngle = 90;

  // Colour sweep up the palette
  Colour bootCols[] = {
    {0,0,60}, {0,0,180}, {60,0,180},
    {140,0,120}, {220,0,60}, {255,0,0}
  };
  for (Colour c : bootCols) {
    setRGB(c.r, c.g, c.b);
    delay(140);
  }
  setRGB(0, 0, 0);
  delay(100);

  // Rising tone
  tone(PIN_BUZZER, TONE_BOOT_NOTE_1, 100); delay(140);
  tone(PIN_BUZZER, TONE_BOOT_NOTE_2, 100); delay(140);
  tone(PIN_BUZZER, TONE_BOOT_NOTE_3, 200); delay(300);
  noTone(PIN_BUZZER);

  // Barrel flash
  for (int i = 0; i < 3; i++) {
    setBarrel(true, true); delay(80);
    setBarrel(false, false); delay(80);
  }

  // Laser flash (brief)
  digitalWrite(PIN_LASER, HIGH); delay(120);
  digitalWrite(PIN_LASER, LOW);

  Serial.println(F("  Boot OK. Online."));
}
