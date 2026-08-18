# StomperAYRES Controller

Aplicação desktop nativa para acompanhar em tempo real um controlador de pedal, o estado de MIDI/Ableton e o afinador de guitarra.

## O que demonstra

- Interface nativa em C++20 com JUCE, voltada a monitores de palco.
- Leitura de mensagens MIDI e atualização do estado visual do pedalboard.
- Ponte local com Ableton para transporte, contexto e estado do afinador.
- Captura de áudio para afinador mono e polifônico, com seleção de dispositivo.
- Diagnóstico de entrada de áudio e um utilitário de linha de comando para inspeção.
- Testes automatizados do núcleo de MIDI, ponte, afinador, interface e diagnóstico.

## Tecnologias

- C++20
- JUCE 8.0.12
- CMake e Ninja
- Microsoft Visual Studio Build Tools

## Validação

No Windows, execute:

```bat
StomperAYRES_JUCE\build-release.bat
```

O script configura o projeto, compila o aplicativo e executa `StomperAYRESCoreTests`.

## Estrutura publicada

O repositório mantém apenas o projeto nativo em `StomperAYRES_JUCE` e o executável em `dist`. Artefatos de build, dependências, registros de inspeção e arquivos locais ficam fora do Git.
