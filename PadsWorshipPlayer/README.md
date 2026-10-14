PADS WORSHIP PLAYER
===================

Aplicativo Windows independente para tocar quatro camadas de pads MP3.

Controles:
- Quatro canais com volume individual e controles independentes de tocar/parar.
- Seletor de tom global que troca o MP3 de cada canal para o tom escolhido.
- A troca de tom ou tipo durante a reprodução mantém o pad atual até o novo
  estar pronto e então faz crossfade de 1 a 10 segundos (padrão: 3 segundos).
- O tom novo entra a partir da região sustentada, no segundo 10.
- O botão PARAR TUDO baixa todas as camadas em fade-out de 3 segundos.
- Tom global, pad selecionado e volume de cada canal são salvos no perfil local;
  ao abrir novamente, tudo começa parado.
- Cada pad toca desde o início uma vez; ao chegar ao fim, volta ao segundo 10
  e repete do segundo 10 até o final, sem repetir a introdução baixa.
- Os quatro canais podem tocar sobrepostos.

Os pads foram criados por Kamilla Berg.

Biblioteca:
- Copie a pasta `Pads` ao lado do executável.
- Dentro de `Pads`, preserve as pastas de coleção e as pastas de cada tipo de pad.
- Cada tipo precisa conter os 12 MP3s de tom: C, Csus, D, Dsus, E, F, Fsus,
  G, Gsus, A, Asus e B.

Compilar o executável portátil no Windows (SDK .NET 10 necessário):

```powershell
.\build-portable.ps1
```

Preparar a pasta para compartilhar:

```powershell
.\package-portable.ps1
```

O script cria a pasta portátil e um ZIP para compartilhar, ambos com o executável
e a biblioteca completa de áudio. A biblioteca pesa 1,81 GiB; o ZIP, cerca de
1,95 GiB.
