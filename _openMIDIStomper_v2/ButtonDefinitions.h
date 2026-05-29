#ifndef BUTTON_DEFINITIONS_H
#define BUTTON_DEFINITIONS_H

#include <MIDIUSB.h>

// Define o número de linhas, colunas, botões, bancos e mensagens
#define NUM_ROWS 2
#define NUM_COLS 4
#define N_BUTTONS (NUM_COLS * NUM_ROWS)
#define N_BANKS N_BUTTONS
#define N_MESSAGES 5

byte rowPins[NUM_ROWS] = { 15, 14 };          // Pinos para as linhas
byte colPins[NUM_COLS] = { 21, 20, 19, 16 };  // Pinos para as colunas

// LEDs
#define N_LEDS 8
byte ledPin[N_LEDS] = { 2, 3, 4, 5, 6, 7, 8, 9 };  // Pinos para os LEDs

// Configurações de tempo
#define DEBOUNCE_DELAY 10
#define LONG_PRESS_DURATION 400  // 400 milisegundo

// Banco atual
int currentBank = 0;

// Tipos de mensagem MIDI
enum MidiMessageType { NN, CC, PC, T };

// Matrizes de configuração MIDI
byte MESSAGE_TYPE[N_BANKS][N_BUTTONS][N_MESSAGES];
byte MESSAGE_VAL[N_BANKS][N_BUTTONS][N_MESSAGES];
byte MESSAGE_CH[N_BANKS][N_BUTTONS][N_MESSAGES];

// Variáveis de estado dos botões
byte buttonCState[N_BUTTONS] = { 0 };
byte buttonPState[N_BUTTONS] = { 0 };
unsigned long buttonPressStartTime[N_BUTTONS] = { 0 };
boolean longPressDetected[N_BUTTONS] = { false };
byte toggleVelocity[N_BUTTONS] = { 0 }; // Guarda o último valor enviado (0 ou 127)
boolean isAnyButtonPressed = false;

// Protótipo da função
void initMessageArrays();

#endif