# Pads Worship VST3

Instrumento VST3 para Windows x64. Os pads foram criados por **Kamilla Berg**.

## Instalação no REAPER

Copie a pasta inteira Pads Worship.vst3 para
%LOCALAPPDATA%\Programs\Common\VST3 ou C:\Program Files\Common Files\VST3.
No REAPER, abra Preferências → Plug-ins → VST e peça um novo escaneamento.
Insira Pads Worship como instrumento numa pista estéreo.

O REAPER controla a placa de áudio; o plugin não abre ASIO/WASAPI. Os quatro
botões TOCAR/PARAR funcionam independentemente do transporte do projeto.

## Controles

- Quatro tipos de pad, faders independentes, tom global e PARAR TUDO.
- Troca de tom ou tipo enquanto toca: MP3 antigo continua até o novo estar
  pronto; então ocorre crossfade ajustável entre 1 e 10 segundos (padrão 3).
- PARAR/PARAR TUDO: fade-out de 3 segundos.
- Início de 0:00 apenas na primeira execução; depois loop de 0:10 até o fim.
  Na troca ao vivo, o novo tom começa na região sustentada a partir de 0:10.
- O projeto salva tom, tipos, faders e duração do crossfade. Ao reabrir,
  os pads ficam parados.

Os 144 MP3s ficam em Pads Worship.vst3\Contents\Resources\Pads. O bundle
completo tem cerca de 1,8 GiB de áudio e não depende do aplicativo Windows.

## Compilação

Execute build-release.bat num Windows x64 com Visual Studio Build Tools e
o compilador C++ instalados. O script reutiliza JUCE local quando disponível;
caso contrário, CMake baixa JUCE 8.0.12. Depois execute
package-portable.ps1 para incluir a biblioteca e criar o ZIP.

O nome de alguns MP3s usa Csus, Dsus etc. O seletor conserva o mapeamento
herdado do aplicativo Windows (rótulos C#, D# etc.). Confirme a nomenclatura
musical com a criadora dos pads antes de mudar esses rótulos.
