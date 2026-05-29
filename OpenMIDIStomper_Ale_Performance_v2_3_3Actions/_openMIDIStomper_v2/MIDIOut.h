#ifndef MIDI_OUT_H
#define MIDI_OUT_H

#include "ButtonDefinitions.h"
#include "PerformanceConfig.h"

void noteOn(byte channel, byte pitch, byte velocity);
void noteOff(byte channel, byte pitch, byte velocity);
void controlChange(byte channel, byte control, byte value);
void programChange(byte channel, byte program);
void sendMidiTarget(const MidiTarget &target, bool turnOn);
void sendConfiguredMessage(int bank, int buttonIndex, int messageIndex, byte value);
void sendConfiguredMessages(int bank, int buttonIndex, byte value);
bool isConfiguredMessageEnabled(int bank, int buttonIndex, int messageIndex);
byte getLowValueForMessage(byte messageType, int controllerNumber);

byte getLowValueForMessage(byte messageType, int controllerNumber) {
  if (messageType == CC || messageType == T) {
    return DEFAULT_CC_OFF_VALUE;
  }

  return DEFAULT_NOTE_OFF_VALUE;
}

bool isConfiguredMessageEnabled(int bank, int buttonIndex, int messageIndex) {
  if (bank < 0 || bank >= N_BANKS) return false;
  if (buttonIndex < 0 || buttonIndex >= N_BUTTONS) return false;
  if (messageIndex < 0 || messageIndex >= N_MESSAGES) return false;

  return MESSAGE_VAL[bank][buttonIndex][messageIndex] >= 0;
}

void sendMidiTarget(const MidiTarget &target, bool turnOn) {
  byte value = turnOn ? target.onValue : target.offValue;

  switch (target.type) {
    case PC:
      if (turnOn) {
        programChange(target.channel, (byte)target.number);
      }
      break;

    case NN:
      if (turnOn) {
        noteOn(target.channel, (byte)target.number, value);
      } else {
        noteOff(target.channel, (byte)target.number, value);
      }
      break;

    case CC:
    case T:
    default:
      controlChange(target.channel, (byte)target.number, value);
      break;
  }

  MidiUSB.flush();
}

void sendConfiguredMessage(int bank, int buttonIndex, int messageIndex, byte value) {
  if (!isConfiguredMessageEnabled(bank, buttonIndex, messageIndex)) {
    return;
  }

  byte messageType = MESSAGE_TYPE[bank][buttonIndex][messageIndex];
  byte channel = MESSAGE_CH[bank][buttonIndex][messageIndex];
  int messageValue = MESSAGE_VAL[bank][buttonIndex][messageIndex];

  switch (messageType) {
    case PC:
      if (value > 0) {
        programChange(channel, (byte)messageValue);
      }
      break;

    case NN:
      if (value > 0) {
        noteOn(channel, (byte)messageValue, value);
      } else {
        noteOff(channel, (byte)messageValue, value);
      }
      break;

    case CC:
    case T:
    default:
      controlChange(channel, (byte)messageValue, value);
      break;
  }
}

void sendConfiguredMessages(int bank, int buttonIndex, byte value) {
  bool sentSomething = false;

  for (int msg = 0; msg < N_MESSAGES; msg++) {
    if (isConfiguredMessageEnabled(bank, buttonIndex, msg)) {
      sendConfiguredMessage(bank, buttonIndex, msg, value);
      sentSomething = true;
    }
  }

  if (sentSomething) {
    MidiUSB.flush();
  }
}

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
