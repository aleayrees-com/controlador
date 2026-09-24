# StomperAYRES Controller

Aplicação desktop nativa para acompanhar em tempo real um controlador de pedal, o estado de MIDI/Ableton e o afinador de guitarra.

## O que demonstra

- Interface nativa em C++20 com JUCE, voltada a monitores de palco.
- Leitura de mensagens MIDI e atualização do estado visual do pedalboard.
- Ponte local com Ableton para transporte, contexto e estado do afinador.
- Captura de áudio para afinador mono e polifônico, com seleção de dispositivo.
- Diagnóstico de entrada de áudio e um utilitário de linha de comando para inspeção.
- Testes automatizados do núcleo de MIDI, ponte, afinador, interface e diagnóstico.

## Pads Worship Player

O reprodutor de pads é um aplicativo Windows independente em `PadsWorshipPlayer`. Ele usa a biblioteca MP3 otimizada em `PadsWorshipPlayer\Pads` e pode ser empacotado com `PadsWorshipPlayer\package-portable.ps1`. O pacote portátil contém cerca de 1,81 GiB de áudio; os MP3s locais não são adicionados ao Git.

## Tecnologias

- Display de pedal: C++20 e JUCE 8.0.12.
- Player de pads: C#, WPF e .NET 10 para Windows.

No Windows, execute `PadsWorshipPlayer\build-portable.ps1` para compilar o
player e `PadsWorshipPlayer\package-portable.ps1` para criar a pasta portátil e
o ZIP com os MP3s. O player salva o tom, os pads e os faders, inicia todos os
canais parados e oferece fade-out de 3 segundos em cada botão Parar e no botão
Parar Tudo. A saída de áudio pode ser escolhida entre dispositivos Windows em
modo compartilhado, drivers ASIO instalados e ReaRoute para enviar o som ao
REAPER quando ele ocupa a placa. O pacote inclui `REAPER-ROTAS.txt` com a
configuração das duas opções de uso simultâneo.

## Estrutura publicada

O repositório inclui os projetos nativos `StomperAYRES_JUCE` e `PadsWorshipPlayer`, além do executável de display em `dist`. Bibliotecas de áudio, artefatos de build, dependências e arquivos locais ficam fora do Git.
