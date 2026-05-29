# OpenMIDIStomper Ale Performance V2.2

Esta versao muda o conceito para um mapa de pedalboard com **dupla funcao em todos os foots musicais**:

- **Clique simples / pressione e solte** = funcao primaria.
- **Duplo clique** = funcao secundaria.
- **Foot 4** continua Tap Tempo fixo e imutavel.
- **Foot 8** continua Global / Preset Mode / Panic.

## Mapa para testar no MIDI View / Ableton

Canal interno `0` = MIDI CH 1. Canal interno `1` = MIDI CH 2.

| Foot | Clique simples / pressione e solte | MIDI | Duplo clique | MIDI |
|---|---|---|---|---|
| 1 | Amp/Drive base | CC46 CH1 127/0 | Mudanca de amp/canal | CC56 CH1 127/0 |
| 2 | Gain/Drive boost | CC47 CH1 127/0 | Ganho extra / lead | CC57 CH1 127/0 |
| 3 | Tremolo | CC48 CH1 127/0 | Chorus / FX alternativo | CC55 CH1 127/0 |
| 4 | Tap Tempo fixo | CC49 CH2 127 ao pressionar, 0 ao soltar | Imutavel | Imutavel |
| 5 | Delay | CC50 CH1 127/0 | Delay 2 / Delay Throw | CC58 CH1 127/0 |
| 6 | Reverb | CC51 CH1 127/0 | Reverb Freeze/Shimmer | CC54 CH1 127/0 |
| 7 | POG / Octave | CC52 CH1 127/0 | POG Alt / Sub/Up | CC59 CH1 127/0 |
| 8 | Global / Preset Mode | interno | Panic/Clean ao segurar | desliga efeitos ativos |

## Janela de duplo clique

A janela esta em `PerformanceConfig.h`:

```cpp
#define DOUBLE_CLICK_WINDOW_MS 350
```

Isso significa que o clique simples espera 350 ms antes de disparar, para dar tempo do segundo clique chegar. Se vier o segundo clique dentro da janela, o clique simples e cancelado e a funcao secundaria e acionada.

## Onde mudar os CCs

Todos os CCs principais estao em `PerformanceConfig.h`, no array:

```cpp
const MidiTarget EFFECT_TARGETS[N_EFFECTS]
```

Exemplo:

```cpp
{ CC, 0, 58, 127, 0 }, // EFFECT_DELAY_ALT
```

Troque o numero `58` pelo CC que quiser mapear no Ableton.

## Presets

Os presets/cenas ficam em:

```cpp
const byte PRESET_SCENES[N_BANKS][N_EFFECTS]
```

Valores:

- `SCENE_OFF` = desliga o efeito.
- `SCENE_ON` = liga o efeito.
- `SCENE_IGNORE` = nao mexe naquele efeito.

## Observacao importante sobre o Ableton

O Ableton recebe MIDI pronto. Quem decide se foi clique simples ou duplo clique e o Arduino.

Para mapear:

1. Ative o controlador em `Link, Tempo & MIDI` com `Remote` ligado.
2. Entre em MIDI Map Mode (`Cmd + M` / `Ctrl + M`).
3. Clique no parametro/macros do rack.
4. Pise no foot correspondente.
5. Saia do MIDI Map Mode.



---

Ver também: README_ALE_PERFORMANCE_V2_3_3ACTIONS.md
