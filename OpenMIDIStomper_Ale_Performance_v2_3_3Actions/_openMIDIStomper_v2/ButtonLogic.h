#ifndef BUTTON_LOGIC_H
#define BUTTON_LOGIC_H

#include "ButtonDefinitions.h"
#include "PerformanceEngine.h"

// ====================================================================== //
// BUTTON LOGIC V2
// Responsabilidade unica: varrer matriz, debounce e emitir eventos crus.
// Decisao musical fica em PerformanceEngine.h.
// ====================================================================== //
int btnStates[NUM_ROWS][NUM_COLS];

void setupButtons();
void scanButtonMatrix();
void processButtonState(byte index);
boolean anyButtonIsDown();
void initMessageArrays();

void setupButtons() {
  for (int row = 0; row < NUM_ROWS; row++) {
    pinMode(rowPins[row], OUTPUT);
    digitalWrite(rowPins[row], HIGH);
  }

  for (int col = 0; col < NUM_COLS; col++) {
    pinMode(colPins[col], INPUT_PULLUP);
  }
}

void scanButtonMatrix() {
  for (int row = 0; row < NUM_ROWS; row++) {
    digitalWrite(rowPins[row], LOW);

    for (int col = 0; col < NUM_COLS; col++) {
      byte buttonIndex = row * NUM_COLS + col;
      buttonCState[buttonIndex] = (digitalRead(colPins[col]) == LOW) ? 1 : 0;
      processButtonState(buttonIndex);
    }

    digitalWrite(rowPins[row], HIGH);
  }
}

void processButtonState(byte index) {
  static unsigned long lastDebounceTime[N_BUTTONS] = { 0 };

  if ((millis() - lastDebounceTime[index]) <= DEBOUNCE_DELAY) {
    return;
  }

  lastDebounceTime[index] = millis();

  if (buttonPState[index] != buttonCState[index]) {
    if (buttonCState[index] > 0) {
      buttonPressStartTime[index] = millis();
      longPressDetected[index] = false;
      performanceOnPress(index);
    } else {
      performanceOnRelease(index);
    }

    buttonPState[index] = buttonCState[index];
    isAnyButtonPressed = anyButtonIsDown();
    return;
  }

  if (buttonCState[index] > 0) {
    performanceOnHold(index);
  }
}

boolean anyButtonIsDown() {
  for (int i = 0; i < N_BUTTONS; i++) {
    if (buttonCState[i] > 0) {
      return true;
    }
  }

  return false;
}

void initMessageArrays() {
  for (int bank = 0; bank < N_BANKS; bank++) {
    for (int btn = 0; btn < N_BUTTONS; btn++) {
      for (int msg = 0; msg < N_MESSAGES; msg++) {
        MESSAGE_TYPE[bank][btn][msg] = NN;
        MESSAGE_VAL[bank][btn][msg] = UNUSED_MESSAGE;
        MESSAGE_CH[bank][btn][msg] = 0;
      }
    }
  }
}

#endif
