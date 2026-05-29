# OpenMIDIStomper Ale Performance V2.3 - 3 Actions

Firmware preparado para o novo fluxo visual do display:

- Clique simples / pressionar e soltar = efeito primário.
- Duplo clique = efeito secundário.
- Pressionar e segurar = terceiro efeito momentary.
- Foot 4 continua Tap Tempo imutável.
- Foot 8 continua Global / Preset / Panic.

## Mapa MIDI V2.3

| Foot | Clique simples | CC | Duplo clique | CC | Segurar | CC |
|---|---|---:|---|---:|---|---:|
| 1 | Drive base | 46 | Amp channel | 56 | Amp Hold | 60 |
| 2 | Gain boost | 47 | Gain extra | 57 | Solo Hold | 61 |
| 3 | Tremolo | 48 | Chorus / FX | 55 | FX Hold | 62 |
| 4 | Tap Tempo | 49 CH2 | interno | - | interno | - |
| 5 | Delay | 50 | Delay 2 / Throw | 58 | Feedback Hold | 63 |
| 6 | Reverb | 51 | Shimmer | 54 | Freeze Hold | 64 |
| 7 | Octave / POG | 52 | POG Alt | 59 | POG Hold | 65 |
| 8 | Tuner / Mute | CC66 CH1 | Preset Mode | CC53 CH1 | Panic / Clean | interno |

## Tempos

Em `PerformanceConfig.h`:

```cpp
#define SINGLE_CLICK_CONFIRM_MS 325
#define DOUBLE_CLICK_WINDOW_MS 650
#define GLOBAL_SINGLE_CLICK_CONFIRM_MS 325
#define GLOBAL_DOUBLE_CLICK_WINDOW_MS 650
#define DUAL_HOLD_MS 450
#define GLOBAL_HOLD_MS 800
```

## Comportamento importante

### Foots musicais 1, 2, 3, 5, 6 e 7

- Clique simples confirma em `SINGLE_CLICK_CONFIRM_MS`.
- Duplo clique continua aceito ate `DOUBLE_CLICK_WINDOW_MS`.
- Se o segundo clique chegar entre 325ms e 650ms, o firmware desfaz o primario e dispara o secundario.
- Se segurar por `DUAL_HOLD_MS`, o firmware envia o CC de hold com valor `127`.
- Ao soltar, o firmware envia o CC de hold com valor `0`.
- Hold não vira clique simples ao soltar.

### Foot 4

Continua imutável:

- Pressionou: `CC49 CH2 127`
- Soltou: sem MIDI, apenas apaga o LED.

### Foot 8

- Pressionou: apenas acende o LED, sem enviar MIDI.
- Clique curto confirmado em `GLOBAL_SINGLE_CLICK_CONFIRM_MS`: liga/desliga Tuner Mode e envia `CC66 CH1`.
- Duplo clique em ate `GLOBAL_DOUBLE_CLICK_WINDOW_MS`: entra/sai do Preset Mode e envia `CC53 CH1` com o estado final.
- Se o duplo clique chegar depois do Tuner ja ter entrado, o firmware desliga o Tuner antes de entrar/sair do Preset.
- Segurar por `GLOBAL_HOLD_MS`: Panic/Clean, desligando todos os efeitos ativos.

## Afinador / mute no Ableton

O firmware nao detecta afinacao. Ele apenas envia o comando global para o display e para o Ableton:

- Tuner ON / mute ON: `CC66 CH1 127`
- Tuner OFF / mute OFF: `CC66 CH1 0`

No Ableton, mapeie esse CC em um `Utility` ou Audio Effect Rack no inicio da cadeia da guitarra. O mute precisa acontecer antes do amp/plugin para o som nao chegar ao processamento nem ao master.

Se a interface de audio estiver com Direct Monitor ligado, esse som pode continuar saindo direto pela interface. Nesse caso, desligue o Direct Monitor ou mute a entrada na propria interface.

## Onde editar CCs

Edite `PerformanceConfig.h`, no array:

```cpp
const MidiTarget EFFECT_TARGETS[N_EFFECTS]
```

## Observação sobre display

Esse firmware combina com o preview de display 3 ações:

- Verde: clique simples.
- Azul: duplo clique.
- Rosa: segurar.
