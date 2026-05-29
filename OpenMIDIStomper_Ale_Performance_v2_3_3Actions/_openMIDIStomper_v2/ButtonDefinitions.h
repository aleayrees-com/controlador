#ifndef BUTTON_DEFINITIONS_H
#define BUTTON_DEFINITIONS_H

#include <MIDIUSB.h>

// ====================================================================== //
// HARDWARE BASE
// Este arquivo deve conhecer apenas o hardware e os arrays de configuracao.
// A logica musical fica em PerformanceEngine.h / PerformanceConfig.h.
// ====================================================================== //
#define NUM_ROWS 2
#define NUM_COLS 4
#define N_BUTTONS (NUM_COLS * NUM_ROWS)
#define N_BANKS N_BUTTONS
#define N_MESSAGES 5

byte rowPins[NUM_ROWS] = { 15, 14 };
byte colPins[NUM_COLS] = { 21, 20, 19, 16 };

#define N_LEDS 8
byte ledPin[N_LEDS] = { 2, 3, 4, 5, 6, 7, 8, 9 };

// ====================================================================== //
// TEMPOS BASE
// ====================================================================== //
#define DEBOUNCE_DELAY 10
#define UNUSED_MESSAGE -1

// Banco/preset atual. Na V2, banco vira cena/preset atual, nao gesto global.
int currentBank = 0;

// Tipos de mensagem MIDI
// NN = Note Number, CC = Control Change, PC = Program Change, T = Toggle CC.
enum MidiMessageType { NN, CC, PC, T };

// Matrizes de configuracao MIDI geradas pelo editor.
// MESSAGE_VAL precisa ser int para aceitar -1 como mensagem desativada.
byte MESSAGE_TYPE[N_BANKS][N_BUTTONS][N_MESSAGES];
int MESSAGE_VAL[N_BANKS][N_BUTTONS][N_MESSAGES];
byte MESSAGE_CH[N_BANKS][N_BUTTONS][N_MESSAGES];

// Estado cru dos botoes, atualizado pelo scanner da matriz.
byte buttonCState[N_BUTTONS] = { 0 };
byte buttonPState[N_BUTTONS] = { 0 };
unsigned long buttonPressStartTime[N_BUTTONS] = { 0 };
boolean longPressDetected[N_BUTTONS] = { false };
boolean isAnyButtonPressed = false;

// Compatibilidade com a versao anterior/editor: guarda ultimo valor latched
// de cada foot configuravel. A engine usa isso junto com effectState[].
byte toggleVelocity[N_BUTTONS] = { 0 };

void initMessageArrays();

#endif
