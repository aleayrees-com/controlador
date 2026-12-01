# Pads Worship VST3

Instrumento VST3 para Windows x64. Pads e programa de **Alexandre Ayres**.

## Instalação no REAPER

Copie a pasta inteira Pads Worship.vst3 para
%LOCALAPPDATA%\Programs\Common\VST3 ou C:\Program Files\Common Files\VST3.
No REAPER, abra Preferências → Plug-ins → VST e peça um novo escaneamento.
Insira Pads Worship como instrumento numa pista estéreo.

O REAPER controla a placa de áudio; o plugin não abre ASIO/WASAPI. Os quatro
botões TOCAR/PARAR funcionam independentemente do transporte do projeto.

## Controles

- Quatro tipos de pad, faders independentes, tom global e PARAR TUDO.
- A lista de tons abre dentro do VST e pode ser rolada. Digite uma nota no campo
  NOTA (por exemplo C, F# ou Bb) e pressione Enter para mudar o tom global.
- Troca de tom ou tipo enquanto toca: MP3 antigo continua até o novo estar
  pronto; então ocorre crossfade ajustável entre 1 e 10 segundos (padrão 3).
- PARAR/PARAR TUDO: fade-out de 3 segundos.
- Início de 0:00 apenas na primeira execução; depois loop de 0:10 até o fim.
  Na troca ao vivo, o novo tom começa na região sustentada a partir de 0:10.
- O projeto salva tom, tipos, faders e duração do crossfade. Ao reabrir,
  os pads ficam parados.

## Drum pads

Os drum pads ficam acima dos quatro faders, na mesma tela. Os 12 blocos correspondem, nesta ordem, às teclas
`1 2 3 4 5 6 7 8 9 0 - =` do computador. Clique em SOM em cada bloco para
escolher manualmente um WAV ou MP3. Clique em ATIVAR DRUMS para liberar os blocos.
Clique com o botão direito num bloco com som para removê-lo após confirmação.
Isso limpa a atribuição do bloco sem apagar o arquivo original do computador.
As teclas funcionam com o REAPER em primeiro plano, mesmo que o VST esteja
fechado ou outro plugin esteja à frente; o teclado numérico também aceita os
dígitos. CTRL, ALT e tecla Windows não disparam sons. Com a trava ativa, os
drums não tocam. Travar interrompe todos os samples e loops em execução.

Clique em ATRIBUIR LOOP+BPM para abrir o modo de atribuição. Os blocos mudam de cor;
clique em cada bloco para marcar ou desmarcar o loop com sincronização ao BPM
do REAPER (amarelo neon). O plugin estima o BPM original do arquivo. Se a
estimativa não corresponder ao sample, selecione o bloco e corrija o campo
BPM ORIGINAL antes de fechar o modo. A duração muda sem alterar o pitch. Clique
em FECHAR LOOP+BPM para voltar à execução. Se os drums estavam ativados antes
da atribuição, voltam ativados ao sair. Em execução, azul indica repouso e
vermelho neon indica som tocando. Um bloco com loop liga no primeiro toque e
desliga no segundo; os demais tocam uma vez desde o início. O volume geral dos
drums é independente dos quatro faders. PARAR TUDO interrompe também os drums.
O modo de atribuição bloqueia os drums durante a edição.
Com os drums bloqueados, os blocos ficam acinzentados.

Para os loops Gospel e Shaker que trazem BPM no nome, o plugin confere se a
duração fecha compassos completos antes de usar esse valor. Em 6POR8, considera
três tempos de semínima por compasso. O SHAKER LOOP 110BPM 014 não fecha o
compasso esperado e aparece como REVISAR LOOP; ele pode tocar, mas não é
sincronizado automaticamente. Com o transporte do REAPER em execução, os loops
validados entram na próxima barra de compasso. Os sons sem loop continuam
disparando imediatamente. Quando o transporte está parado, o loop inicia no
toque e segue o BPM atual do REAPER.

Os samples curtos ficam decodificados na memória para reduzir a espera após
apertar a tecla. O tempo entre a tecla e o áudio ouvido também depende do
driver e do buffer configurados em Preferências → Áudio → Dispositivo do
REAPER; o plugin não altera essas configurações.

Os samples escolhidos são copiados para a biblioteca local do plugin. As
atribuições dos blocos, a seleção de loop e o BPM original são salvos imediatamente em
`%APPDATA%\Pads Worship\DrumSamples\DrumKit.xml` e voltam ao abrir o REAPER,
mesmo sem salvar o projeto. Projetos antigos fornecem as atribuições quando
ainda não existe um kit local; depois disso, prevalece o kit local mais recente.
O VST3 sozinho não leva esses arquivos para outro computador. Use EXPORTAR KIT
para criar um ZIP com apenas os sons usados;
no outro computador, instale o VST3 e use IMPORTAR KIT.

A sincronização usa SoundTouch 2.4.1 como DLL separada, sob LGPL 2.1. A DLL,
a licença e o código-fonte correspondente acompanham o pacote VST3 em
`Contents\Resources\ThirdParty`. O código upstream está em
https://codeberg.org/soundtouch/soundtouch (commit f738b1132ec1fd56efc90367898244cf52d9e6a5).

O VST sempre acompanha o volume geral e o mudo do notebook, inclusive nos
quatro pads contínuos e nos drum pads. Não há opção para desligar esse vínculo.

Os 48 MP3s da biblioteca Continuous Pads ficam em
`Pads Worship.vst3\Contents\Resources\Pads`: Ambients Worship, Cathedral Pad,
Cinematic Pads e Feedback Pad, cada um com 12 tons. São os primeiros 120
segundos dos arquivos originais, cortados em quadros MP3 sem recompressão.
O VST toca a introdução uma vez e repete o trecho a partir do segundo 10.
A junção musical no fim desses arquivos ainda precisa ser conferida por audição
no REAPER antes do uso ao vivo. Projetos que selecionavam uma das oito famílias
retiradas precisam escolher uma das quatro disponíveis.

## Controle pelo celular

O VST inclui `Pads Worship Remote.exe` dentro da pasta Resources e inicia o
controle do celular em segundo plano. No VST, clique em CELULAR / QR para
abrir a configuração em um pop-up. Escaneie o QR Code com o celular: o link abre e
autoriza o controle automaticamente, sem digitar PIN. O QR dura cerca de
90 segundos e só aceita um pareamento. Sem câmera, abra o link completo do
notebook e digite o PIN de quatro dígitos. Ele muda a cada dois minutos e
aceita até cinco erros por código. O pareamento fica salvo no celular e no
notebook, então não é preciso repeti-lo na próxima abertura. Um novo
pareamento substitui o celular anterior. ESQUECER CELULAR revoga o acesso
após dois cliques de confirmação. O áudio continua no REAPER; o celular
envia somente comandos.
O controle local funciona pelo ponto de acesso do celular, sem internet.
O link `pads.ayresads.com.br` funciona pela internet somente após o
proprietário do portal cadastrar o notebook e instalar nele sua configuração
individual. Cada notebook tem um identificador e uma chave exclusivos.
Na primeira execução local, permita acesso no Firewall do Windows para a rede
do ponto de acesso. O BPM mostrado no celular vem do REAPER e é alterado nele.
Fechar a janela de configuração do notebook apenas a esconde; o controle
segue em segundo plano. Quando o VST sai do REAPER, a interface do celular
fica cinza e bloqueia comandos; ao reabrir o VST, o celular autorizado volta
automaticamente. O acesso manual exige o link individual exibido pelo VST,
pois o portal atende vários notebooks.

## Compilação

Execute build-release.bat num Windows x64 com Visual Studio Build Tools e
o compilador C++ instalados. O script reutiliza JUCE local quando disponível;
caso contrário, CMake baixa JUCE 8.0.12. Depois execute
package-portable.ps1 para incluir a biblioteca e criar o ZIP.

O nome de alguns MP3s usa Csus, Dsus etc. O seletor conserva o mapeamento
herdado do aplicativo Windows (rótulos C#, D# etc.). Confirme a nomenclatura
musical antes de mudar esses rótulos.
