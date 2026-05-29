#ifndef PERFORMANCE_CONFIG_H
#define PERFORMANCE_CONFIG_H

#include "ButtonDefinitions.h"

// ====================================================================== //
// LAYOUT FISICO DOS FOOTS - indices comecam em 0
// ====================================================================== //
#define FOOT_AMP_DRIVE 0
#define FOOT_GAIN_DRIVE 1
#define FOOT_FX 2
#define FOOT_TAP_TEMPO 3   // Foot 4: imutavel em todos os modos
#define FOOT_DELAY 4
#define FOOT_REVERB 5
#define FOOT_POG 6
#define FOOT_GLOBAL 7      // Preset mode / Panic

// ====================================================================== //
// JANELAS DE GESTO
// Clique simples confirma primeiro; duplo clique continua aceito ate a janela cheia.
// Hold dispara uma terceira funcao momentary depois de DUAL_HOLD_MS.
// ====================================================================== //
#define SINGLE_CLICK_CONFIRM_MS 325
#define DOUBLE_CLICK_WINDOW_MS 650
#define GLOBAL_SINGLE_CLICK_CONFIRM_MS 325
#define GLOBAL_DOUBLE_CLICK_WINDOW_MS 650
#define DUAL_HOLD_MS 450
#define GLOBAL_HOLD_MS 800

// ====================================================================== //
// VALORES MIDI PADRAO
// Canal interno 0 = MIDI CH 1. Canal interno 1 = MIDI CH 2.
// ====================================================================== //
#define MIDI_ON_VALUE 127
#define MIDI_OFF_VALUE 0
#define DEFAULT_CC_OFF_VALUE 0
#define DEFAULT_NOTE_OFF_VALUE 0

// ====================================================================== //
// TARGETS MIDI
// A V2.3 deixa os CCs principais aqui para ficar facil mapear no Ableton.
// ====================================================================== //
struct MidiTarget {
  byte type;
  byte channel;
  int number;
  byte onValue;
  byte offValue;
};

const MidiTarget TAP_TEMPO_TARGET = { CC, 1, 49, 127, 0 };
const MidiTarget TUNER_MODE_TARGET = { CC, 0, 66, 127, 0 }; // CH1: tuner/mute Ableton
const MidiTarget GLOBAL_PRESET_TARGET = { CC, 0, 53, 127, 0 }; // CH1: Foot 8 visible global/preset ping

// ====================================================================== //
// ROLES / EFEITOS
// Todos os foots musicais sao 3-function:
// - clique simples / pressione e solte = efeito primario
// - duplo clique = efeito secundario
// - pressionar e segurar = efeito hold momentary
// Foot 4 continua Tap Tempo fixo. Foot 8 continua Global.
// ====================================================================== //
enum FootRole {
  ROLE_THREE_FUNCTION,
  ROLE_TAP_TEMPO_LOCKED,
  ROLE_PRESET_GLOBAL
};

enum EffectSlot {
  EFFECT_AMP_DRIVE,       // Foot 1 simples: clean/base amp
  EFFECT_AMP_CHANGE,      // Foot 1 duplo: OD1 em cima do clean
  EFFECT_AMP_HOLD,        // Foot 1 hold: amp hold / momentary

  EFFECT_GAIN_DRIVE,      // Foot 2 simples: amp Rhythm
  EFFECT_GAIN_EXTRA,      // Foot 2 duplo: amp Lead
  EFFECT_GAIN_HOLD,       // Foot 2 hold: solo hold / momentary

  EFFECT_TREMOLO,         // Foot 3 simples: tremolo
  EFFECT_CHORUS,          // Foot 3 duplo: chorus / FX alternativo
  EFFECT_FX_HOLD,         // Foot 3 hold: FX hold / momentary

  EFFECT_DELAY,           // Foot 5 simples: delay
  EFFECT_DELAY_ALT,       // Foot 5 duplo: delay throw / delay 2
  EFFECT_DELAY_HOLD,      // Foot 5 hold: feedback hold / momentary

  EFFECT_REVERB,          // Foot 6 simples: reverb
  EFFECT_REVERB_ALT,      // Foot 6 duplo: shimmer / reverb alt
  EFFECT_REVERB_HOLD,     // Foot 6 hold: freeze hold / momentary

  EFFECT_POG,             // Foot 7 simples: POG/octave
  EFFECT_POG_ALT,         // Foot 7 duplo: POG alt/sub/up
  EFFECT_POG_HOLD,        // Foot 7 hold: POG hold / momentary

  EFFECT_NONE,
  N_EFFECTS = EFFECT_NONE
};

// ====================================================================== //
// MAPA MIDI DOS EFEITOS
// Ajuste CC/canal/valores aqui conforme o rack do Ableton.
// ====================================================================== //
const MidiTarget EFFECT_TARGETS[N_EFFECTS] = {
  // type, ch, cc/note/pc, on, off
  { CC, 0, 46, 127, 0 }, // EFFECT_AMP_DRIVE
  { CC, 0, 56, 127, 0 }, // EFFECT_AMP_CHANGE
  { CC, 0, 60, 127, 0 }, // EFFECT_AMP_HOLD

  { CC, 0, 47, 127, 0 }, // EFFECT_GAIN_DRIVE
  { CC, 0, 57, 127, 0 }, // EFFECT_GAIN_EXTRA
  { CC, 0, 61, 127, 0 }, // EFFECT_GAIN_HOLD

  { CC, 0, 48, 127, 0 }, // EFFECT_TREMOLO
  { CC, 0, 55, 127, 0 }, // EFFECT_CHORUS
  { CC, 0, 62, 127, 0 }, // EFFECT_FX_HOLD

  { CC, 0, 50, 127, 0 }, // EFFECT_DELAY
  { CC, 0, 58, 127, 0 }, // EFFECT_DELAY_ALT
  { CC, 0, 63, 127, 0 }, // EFFECT_DELAY_HOLD

  { CC, 0, 51, 127, 0 }, // EFFECT_REVERB
  { CC, 0, 54, 127, 0 }, // EFFECT_REVERB_ALT / Shimmer
  { CC, 0, 64, 127, 0 }, // EFFECT_REVERB_HOLD / Freeze Hold

  { CC, 0, 52, 127, 0 }, // EFFECT_POG
  { CC, 0, 59, 127, 0 }, // EFFECT_POG_ALT
  { CC, 0, 65, 127, 0 }  // EFFECT_POG_HOLD
};

struct FootConfig {
  byte role;
  byte primaryEffect;
  byte secondaryEffect;
  byte holdEffect;
  byte led;
};

const FootConfig FOOT_CONFIG[N_BUTTONS] = {
  { ROLE_THREE_FUNCTION,  EFFECT_AMP_DRIVE,   EFFECT_AMP_CHANGE,  EFFECT_AMP_HOLD,    FOOT_AMP_DRIVE },
  { ROLE_THREE_FUNCTION,  EFFECT_GAIN_DRIVE,  EFFECT_GAIN_EXTRA,   EFFECT_GAIN_HOLD,   FOOT_GAIN_DRIVE },
  { ROLE_THREE_FUNCTION,  EFFECT_TREMOLO,     EFFECT_CHORUS,       EFFECT_FX_HOLD,     FOOT_FX },
  { ROLE_TAP_TEMPO_LOCKED, EFFECT_NONE,       EFFECT_NONE,         EFFECT_NONE,        FOOT_TAP_TEMPO },
  { ROLE_THREE_FUNCTION,  EFFECT_DELAY,       EFFECT_DELAY_ALT,    EFFECT_DELAY_HOLD,  FOOT_DELAY },
  { ROLE_THREE_FUNCTION,  EFFECT_REVERB,      EFFECT_REVERB_ALT,   EFFECT_REVERB_HOLD, FOOT_REVERB },
  { ROLE_THREE_FUNCTION,  EFFECT_POG,         EFFECT_POG_ALT,      EFFECT_POG_HOLD,    FOOT_POG },
  { ROLE_PRESET_GLOBAL,   EFFECT_NONE,        EFFECT_NONE,         EFFECT_NONE,        FOOT_GLOBAL }
};

// ====================================================================== //
// PRESETS COMO CENAS
// 0 = OFF, 1 = ON, 255 = ignora/nao mexe.
// Hold effects normalmente ficam OFF em cenas porque sao momentary.
// ====================================================================== //
#define SCENE_OFF 0
#define SCENE_ON 1
#define SCENE_IGNORE 255

const byte PRESET_SCENES[N_BANKS][N_EFFECTS] = {
  // AMP, AMP_CHG, AMP_HOLD, GAIN, GAIN_X, GAIN_HOLD, TREM, CHORUS, FX_HOLD, DELAY, DLY_ALT, DLY_HOLD, REVERB, REV_ALT, REV_HOLD, POG, POG_ALT, POG_HOLD
  { SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_ON,  SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF }, // 0 Clean
  { SCENE_ON,  SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_ON,  SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF }, // 1 Amp base
  { SCENE_ON,  SCENE_OFF, SCENE_OFF, SCENE_ON,  SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_ON,  SCENE_OFF, SCENE_OFF, SCENE_ON,  SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF }, // 2 Drive + Delay
  { SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_IGNORE, SCENE_IGNORE, SCENE_OFF, SCENE_IGNORE, SCENE_IGNORE, SCENE_OFF, SCENE_IGNORE, SCENE_IGNORE, SCENE_OFF, SCENE_IGNORE, SCENE_IGNORE, SCENE_OFF }, // 3 reservado; Foot 4 e Tap
  { SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_ON,  SCENE_OFF, SCENE_OFF, SCENE_ON,  SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF }, // 4 Delay/Reverb
  { SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_ON,  SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF }, // 5 Reverb
  { SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_ON,  SCENE_OFF, SCENE_OFF }, // 6 POG
  { SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF, SCENE_OFF }  // 7 Panic/Clean reserva
};

#endif
