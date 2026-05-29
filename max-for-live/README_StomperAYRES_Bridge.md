# StomperAYRES Ableton Bridge

Primeira ponte local entre Ableton Live Suite / Max for Live e o StomperAYRES Foot Display.

## Como usar

1. Abra o StomperAYRES Foot Display.
2. No Ableton, crie uma track qualquer.
3. Adicione um Max Audio Effect vazio.
4. No Max, use Open e escolha `StomperAYRES_Ableton_Bridge.maxpat`.
5. Nao abra `stomperayres_bridge.js`; ele e so o motor interno.
6. A ponte liga sozinha. Se quiser testar, clique em `TEST DISPLAY`.
7. Salve como device `.amxd` se quiser manter no Ableton.

O patch envia JSON por UDP local para `127.0.0.1:49152`.

## Dados enviados

- BPM do Live Set
- Play/Stop
- Tempo atual da música
- Fórmula de compasso
- Track selecionada
- Cena selecionada
