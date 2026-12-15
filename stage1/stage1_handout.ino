// LAB 2: PIN CHANGE INTERRUPT SETUP
#include <avr/interrupt.h>

const int TRIG_PIN = 9;
const int ECHO_PIN = 8;
const int LED_PIN = 13;

// Global volatile variables
volatile uint32_t pulse_start = 0;
volatile uint32_t pulse_end = 0;
volatile bool measurement_done = false;

void setup() {
  Serial.begin(9600);
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  pinMode(LED_PIN, OUTPUT);

  // Enable pin change interrupt on ECHO_PIN (Pin 8 = PCINT0)
  PCICR |= (1 << PCIE0);      // Enable PCINT group 0
  PCMSK0 |= (1 << PCINT0);    // Enable interrupt on PCINT0 (Pin 8)

  // Enable global interrupts
  sei();

  Serial.println("=== Interrupt System Ready ===");
}

void loop() {
  // Send trigger every 200 ms
  static unsigned long last_trigger = 0;
  if (millis() - last_trigger > 200) {
    digitalWrite(TRIG_PIN, HIGH);
    digitalWrite(TRIG_PIN, LOW);
    last_trigger = millis();
  }

  // Blink LED independently (shows system responsiveness)
  static unsigned long last_blink = 0;
  if (millis() - last_blink > 500) {
    digitalWrite(LED_PIN, !digitalRead(LED_PIN));
    last_blink = millis();
  }
}

// Pin Change Interrupt Service Routine
ISR(PCINT0_vect) {
  // This fires when ANY pin in group 0 changes
  // We need to check which pin changed
  bool echo_state = digitalRead(ECHO_PIN);
  if (echo_state == HIGH) {
    Serial.println("Rising Edge Detected!");
  } else {
    Serial.println("Falling Edge Detected!");
  }
}
