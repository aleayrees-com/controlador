#ifndef LED_CONTROL_H
#define LED_CONTROL_H

#include "ButtonDefinitions.h"

// Protótipos
void setupLEDs();
void updateLEDs();
void handleLEDs();
void setLedState(int ledIndex, bool state);

// Inicializa os pinos dos LEDs
void setupLEDs() {
  for (int i = 0; i < N_LEDS; i++) {
    pinMode(ledPin[i], OUTPUT);
    digitalWrite(ledPin[i], LOW);
  }
}

// Função para controlar um LED específico
void setLedState(int ledIndex, bool state) {
  if (ledIndex >= 0 && ledIndex < N_LEDS) {
    digitalWrite(ledPin[ledIndex], state);
  }
}

// Atualiza os LEDs com base no banco atual
void updateLEDs() {
  for (int i = 0; i < N_LEDS; i++) {
    setLedState(i, LOW);
  }
  if (currentBank >= 0 && currentBank < N_LEDS) {
    setLedState(currentBank, HIGH);
  }
}

// Lida com os estados dos LEDs
void handleLEDs() {
  updateLEDs();
}

#endif