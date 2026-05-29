#ifndef BUTTON_LOGIC_H
#define BUTTON_LOGIC_H

#include "ButtonDefinitions.h"
#include "MIDIOut.h"
#include "LEDControl.h"

// Estados dos botões
int btnStates[NUM_ROWS][NUM_COLS];

// Declaração de funções
void printbuttonCState(int index);
void scanButtonMatrix();
void resetActiveToggles(int oldBank);

// Inicializa os pinos dos botões
void setupButtons() {
  for (int row = 0; row < NUM_ROWS; row++) {
    pinMode(rowPins[row], OUTPUT);
    digitalWrite(rowPins[row], HIGH);
  }

  for (int col = 0; col < NUM_COLS; col++) {
    pinMode(colPins[col], INPUT_PULLUP);
  }
}

// ======================================================================
// RESET DOS BOTÕES ATIVOS AO TROCAR DE BANCO
// ======================================================================
// Esta função procura por botões ativos, valor 127, e envia o valor baixo
// usando as configurações do BANCO ANTIGO.
//
// Regra final:
// - Botão 4 / CC49 volta para valor 100
// - Todos os outros CCs voltam para valor 1
// - Notas NN voltam para 0
void resetActiveToggles(int oldBank) {
  for (int btn = 0; btn < N_BUTTONS; btn++) {
    if (toggleVelocity[btn] == 127) {
      byte oldType = MESSAGE_TYPE[oldBank][btn][0];
      byte oldChannel = MESSAGE_CH[oldBank][btn][0];
      int oldController = MESSAGE_VAL[oldBank][btn][0];

      if (oldController < 0) {
        toggleVelocity[btn] = 0;
        setLedState(btn, LOW);
        continue;
      }

      byte lowValue = getLowValueForMessage(oldType, oldController);

      if (oldType == NN) {
        noteOn(oldChannel, (byte)oldController, lowValue);
      } else if (oldType == CC || oldType == T) {
        controlChange(oldChannel, (byte)oldController, lowValue);
      }

      MidiUSB.flush();

      toggleVelocity[btn] = lowValue;
      setLedState(btn, LOW);
    }
  }
}

// Varre a matriz de botões
void scanButtonMatrix() {
  for (int row = 0; row < NUM_ROWS; row++) {
    digitalWrite(rowPins[row], LOW);

    for (int col = 0; col < NUM_COLS; col++) {
      byte buttonIndex = row * NUM_COLS + col;

      if (digitalRead(colPins[col]) == LOW) {
        buttonCState[buttonIndex] = 1;

        if (buttonPState[buttonIndex] == 0) {
          buttonPressStartTime[buttonIndex] = millis();
          longPressDetected[buttonIndex] = false;
        }
      } else {
        buttonCState[buttonIndex] = 0;
      }

      printbuttonCState(buttonIndex);
    }

    digitalWrite(rowPins[row], HIGH);
  }
}

// Processa o estado atual do botão
void printbuttonCState(int index) {
  static unsigned long lastDebounceTime[N_BUTTONS] = { 0 };

  if ((millis() - lastDebounceTime[index]) > DEBOUNCE_DELAY) {
    lastDebounceTime[index] = millis();

    if (buttonPState[index] != buttonCState[index]) {
      if (buttonCState[index] > 0) {
        setLedState(index, HIGH);
        isAnyButtonPressed = true;
      } else {
        bool isToggle = (
          MESSAGE_TYPE[currentBank][index][0] == T ||
          MESSAGE_TYPE[currentBank][index][0] == CC
        );

        if (!isToggle) {
          setLedState(index, LOW);
        }

        if (!longPressDetected[index]) {
          sendMidiMsg(index);
        }

        isAnyButtonPressed = false;
      }

      buttonPState[index] = buttonCState[index];
    } else if (buttonCState[index] > 0 && !longPressDetected[index]) {
      // =============================================================
      // LÓGICA DE TROCA DE BANCO
      // =============================================================
      if ((millis() - buttonPressStartTime[index]) >= LONG_PRESS_DURATION) {
        longPressDetected[index] = true;

        if (currentBank != index) {
          int previousBank = currentBank;
          resetActiveToggles(previousBank);
          currentBank = index;
        }

        updateLEDs();
      }
    }
  }
}

// Inicializa os arrays de mensagens
void initMessageArrays() {
  for (int bank = 0; bank < N_BANKS; bank++) {
    for (int btn = 0; btn < N_BUTTONS; btn++) {
      for (int msg = 0; msg < N_MESSAGES; msg++) {
        MESSAGE_TYPE[bank][btn][msg] = NN;
        MESSAGE_VAL[bank][btn][msg] = -1;
        MESSAGE_CH[bank][btn][msg] = 0;
      }
    }
  }
}

#endif