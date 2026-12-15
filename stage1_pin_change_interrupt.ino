/*
 * =====================================================================
 *  STAGE 1 - PIN CHANGE INTERRUPT ON THE HC-SR04 ECHO PIN
 *  Embedded Systems Final Project (Interrupt-Driven Ultrasonic Sensor)
 * =====================================================================
 *  GOAL OF THIS STAGE
 *    Make the CPU get *told* when ECHO changes, instead of sitting in
 *    pulseIn() waiting. We are NOT measuring time yet (that is Stage 3);
 *    we only prove that both edges (rising + falling) fire an interrupt
 *    while the LED keeps blinking normally.
 *
 *  WIRING (Arduino Uno / ATmega328P)
 *    HC-SR04 VCC  -> 5V
 *    HC-SR04 GND  -> GND
 *    HC-SR04 TRIG -> D9
 *    HC-SR04 ECHO -> D8   (D8 = PB0 = PCINT0)  <-- the interrupt pin
 *    LED          -> D13  (built-in LED)
 *
 *  SKILLS YOU GAIN HERE
 *    1. How pin-change interrupts (PCINT) are enabled with registers
 *    2. Why a PCINT ISR must check the pin level itself
 *    3. Why `volatile` exists
 *    4. Why you keep ISRs tiny (no Serial.print inside!)
 *    5. Why multi-byte variables need atomic reads on an 8-bit CPU
 *    6. Non-blocking timing with millis() instead of delay()
 * =====================================================================
 */

#include <avr/interrupt.h>   // ISR(), sei(), cli()
#include <util/atomic.h>     // ATOMIC_BLOCK: safe way to turn interrupts off briefly

// ---------------------------------------------------------------------
// PIN DEFINITIONS
// ---------------------------------------------------------------------
const int TRIG_PIN = 9;
const int ECHO_PIN = 8;   // MUST be on the same port group as the PCINT you enable below
const int LED_PIN  = 13;

// ---------------------------------------------------------------------
// SHARED VARIABLES (touched by BOTH the ISR and loop())
// ---------------------------------------------------------------------
// KNOW THIS: `volatile` tells the compiler "this value can change behind
// your back (inside an ISR) - always re-read it from RAM". Without it, the
// compiler may cache the value in a CPU register inside loop() and your
// code will never see the ISR's update. Classic embedded bug.
volatile uint16_t rising_count  = 0;   // how many rising edges we've seen
volatile uint16_t falling_count = 0;   // how many falling edges we've seen
volatile bool     edge_pending  = false; // ISR -> loop() "something happened" flag

// ---------------------------------------------------------------------
// SETUP
// ---------------------------------------------------------------------
void setup() {
  Serial.begin(9600);

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  pinMode(LED_PIN,  OUTPUT);

  // KNOW THIS: the ATmega328P has THREE pin-change "groups":
  //   Group 0 (PCINT0..7)   = port B = D8..D13   -> PCIE0 / PCMSK0
  //   Group 1 (PCINT8..14)  = port C = A0..A5    -> PCIE1 / PCMSK1
  //   Group 2 (PCINT16..23) = port D = D0..D7    -> PCIE2 / PCMSK2
  // Pin 8 is PB0 = PCINT0, so it lives in group 0.
  //
  // Enabling needs TWO switches (like a building breaker + a room switch):
  //   1) PCICR  : enable the whole GROUP    (PCIE0)
  //   2) PCMSK0 : enable the specific PIN   (PCINT0)
  //
  // `|=` sets our bit WITHOUT touching other bits. `1 << n` builds a mask
  // with only bit n set.
  PCICR  |= (1 << PCIE0);    // enable pin-change interrupts for group 0 (D8-D13)
  PCMSK0 |= (1 << PCINT0);   // ...but only let D8 (PCINT0) actually trigger it

  // KNOW THIS: global interrupts are enabled by default in Arduino, but
  // calling sei() makes the intent explicit. (cli() = disable, sei() = enable)
  sei();

  Serial.println(F("=== Stage 1: Interrupt System Ready ==="));
}

// ---------------------------------------------------------------------
// INTERRUPT SERVICE ROUTINE
// ---------------------------------------------------------------------
// KNOW THIS: the vector name must be EXACTLY PCINT0_vect for group 0.
// (Typo = the chip jumps to a default handler and resets. Painful to debug.)
//
// KNOW THIS: the hardware fires this on ANY change of ANY enabled pin in
// the group - rising OR falling. It does NOT tell you which edge it was,
// so we read the pin level ourselves:
//    pin HIGH -> it just went up   (rising edge)
//    pin LOW  -> it just went down (falling edge)
ISR(PCINT0_vect) {
  // Direct port read: PINB bit 0 is D8. This is ~1 clock cycle versus
  // ~50 for digitalRead(). Speed matters inside ISRs.
  if (PINB & (1 << PB0)) {
    rising_count++;
  } else {
    falling_count++;
  }
  edge_pending = true;

  // WHY NO Serial.print HERE?
  //  - The lab's starter code prints inside the ISR. It "works" in a
  //    simulator but is a bad habit: Serial transmits using its OWN
  //    interrupt, and interrupts are disabled while inside an ISR. If the
  //    TX buffer fills up, print() waits forever for an interrupt that can
  //    never run -> deadlock. Printing is also very slow (ms) while edges
  //    can arrive within microseconds.
  //  RULE: ISR = set a flag / grab a number / leave. loop() does the slow work.
}

// ---------------------------------------------------------------------
// MAIN LOOP  (nothing in here may block!)
// ---------------------------------------------------------------------
void loop() {
  // ---- Task A: send a trigger pulse every 200 ms ----------------------
  // KNOW THIS: millis() timing is "non-blocking". Instead of delay(200)
  // (CPU frozen), we ask "has 200 ms passed since last time?" and carry on
  // if not. `static` keeps the variable alive between loop() calls.
  static unsigned long last_trigger = 0;
  if (millis() - last_trigger >= 200) {
    last_trigger = millis();
    send_trigger();
  }

  // ---- Task B: blink LED every 500 ms, independent of the sensor ------
  // If this keeps blinking steadily while the sensor works, you've proven
  // the system is non-blocking. With pulseIn() it would stutter/freeze.
  static unsigned long last_blink = 0;
  if (millis() - last_blink >= 500) {
    last_blink = millis();
    digitalWrite(LED_PIN, !digitalRead(LED_PIN));
  }

  // ---- Task C: report what the ISR saw --------------------------------
  if (edge_pending) {
    // KNOW THIS: the ATmega is an 8-bit CPU. Reading a 16-bit variable
    // takes TWO instructions. If an interrupt fires between them, you get
    // half-old/half-new garbage (a "torn read"). ATOMIC_BLOCK disables
    // interrupts just long enough to copy safely, then restores them.
    uint16_t rises, falls;
    ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
      rises = rising_count;
      falls = falling_count;
      edge_pending = false;
    }
    Serial.print(F("Rising edges: "));
    Serial.print(rises);
    Serial.print(F(" | Falling edges: "));
    Serial.println(falls);
  }
}

// ---------------------------------------------------------------------
// HELPER: HC-SR04 trigger pulse
// ---------------------------------------------------------------------
// KNOW THIS: the sensor needs a clean HIGH pulse of at least 10 us on
// TRIG. The lab's starter code skips the delay (two back-to-back
// digitalWrites is only ~8 us) - real hardware may ignore that. After
// TRIG, the sensor sends 8 ultrasonic bursts, then raises ECHO HIGH
// until the echo returns -> that HIGH width is distance (Stages 3-4).
// delayMicroseconds(10) is an acceptable tiny blocking delay.
void send_trigger() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);    // make sure we start from a clean LOW
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);   // required minimum pulse width
  digitalWrite(TRIG_PIN, LOW);
}
