#ifndef MIDI_OUT_H
#define MIDI_OUT_H

#include "ButtonDefinitions.h"
#include "LEDControl.h"

// Declarações antecipadas
void noteOn(byte channel, byte pitch, byte velocity);
void noteOff(byte channel, byte pitch, byte velocity);
void controlChange(byte channel, byte control, byte value);
void programChange(byte channel, byte program);

// ======================================================================
// VALOR BAIXO DO TOGGLE
// ======================================================================
// Regra final:
// - Botão 4 / CC49 alterna entre 100 e 127
// - Todos os outros CCs alternam entre 1 e 127
// - Notas NN continuam usando 0 como valor baixo
byte getLowValueForMessage(byte messageType, int controllerNumber) {
  if (messageType == CC || messageType == T) {
    if (controllerNumber == 49) {
      return 100;
    }

    return 1;
  }

  return 0;
}

// Função principal de envio de mensagens MIDI
void sendMidiMsg(int buttonIndex) {
  byte messageType = MESSAGE_TYPE[currentBank][buttonIndex][0];
  byte channel = MESSAGE_CH[currentBank][buttonIndex][0];
  int controllerNumber = MESSAGE_VAL[currentBank][buttonIndex][0];

  if (controllerNumber < 0) {
    return;
  }

  switch (messageType) {
    case PC:
      programChange(channel, (byte)controllerNumber);
      MidiUSB.flush();
      break;

    case NN:
    case CC:
    case T: {
      byte lowValue = getLowValueForMessage(messageType, controllerNumber);

      // Se estava em 127, volta para o valor baixo.
      // CC49 volta para 100.
      // Outros CCs voltam para 1.
      // NN volta para 0.
      byte valueToSend = (toggleVelocity[buttonIndex] == 127) ? lowValue : 127;

      if (messageType == NN) {
        noteOn(channel, (byte)controllerNumber, valueToSend);
      } else {
        controlChange(channel, (byte)controllerNumber, valueToSend);
      }

      MidiUSB.flush();
      toggleVelocity[buttonIndex] = valueToSend;
      break;
    }
  }
}

// Funções auxiliares para envio de pacotes MIDI
void noteOn(byte channel, byte pitch, byte velocity) {
  midiEventPacket_t noteOn = { 0x09, (uint8_t)(0x90 | channel), pitch, velocity };
  MidiUSB.sendMIDI(noteOn);
}

void noteOff(byte channel, byte pitch, byte velocity) {
  midiEventPacket_t noteOff = { 0x08, (uint8_t)(0x80 | channel), pitch, velocity };
  MidiUSB.sendMIDI(noteOff);
}

void controlChange(byte channel, byte control, byte value) {
  midiEventPacket_t event = { 0x0B, (uint8_t)(0xB0 | channel), control, value };
  MidiUSB.sendMIDI(event);
}

void programChange(byte channel, byte program) {
  midiEventPacket_t message = { 0x0C, (uint8_t)(0xC0 | channel), program, 0 };
  MidiUSB.sendMIDI(message);
}

#endif