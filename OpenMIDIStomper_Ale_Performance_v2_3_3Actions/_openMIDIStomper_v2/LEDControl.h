#ifndef LED_CONTROL_H
#define LED_CONTROL_H

#include "ButtonDefinitions.h"

void setupLEDs();
void setLedState(int ledIndex, bool state);
void clearAllLEDs();

void setupLEDs() {
  for (int i = 0; i < N_LEDS; i++) {
    pinMode(ledPin[i], OUTPUT);
    digitalWrite(ledPin[i], LOW);
  }
}

void setLedState(int ledIndex, bool state) {
  if (ledIndex >= 0 && ledIndex < N_LEDS) {
    digitalWrite(ledPin[ledIndex], state ? HIGH : LOW);
  }
}

void clearAllLEDs() {
  for (int i = 0; i < N_LEDS; i++) {
    setLedState(i, LOW);
  }
}

#endif
