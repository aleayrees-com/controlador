# Controle do Pads Worship pelo celular

1. No notebook, abra **Pads Worship Remote.exe** e deixe o REAPER com o VST aberto.
2. Mantenha o notebook com internet. Se estiver usando o controle local, conecte o notebook ao ponto de acesso Wi-Fi do celular.
3. No navegador do celular, abra o endereço exibido no programa do notebook.
4. Escaneie o QR Code na seção CELULAR / QR do VST: o celular abre o controle já vinculado. Sem câmera, abra o link completo do notebook e digite o PIN de quatro dígitos. O PIN muda a cada dois minutos e aceita até cinco erros.

O celular controla o VST pelo endereço próprio do notebook no portal ou pelo Wi-Fi local. O áudio permanece no REAPER. A página permite mudar o tom global, ligar e desligar as quatro camadas, mover os faders, disparar e travar os drums, ajustar o volume dos drums e parar tudo. Os sons e a atribuição de loop continuam sendo editados na janela do VST. O BPM exibido vem do REAPER; o andamento é alterado no REAPER. O pareamento fica salvo no navegador e neste notebook: nas próximas sessões, basta abrir o link. Um novo pareamento substitui o celular anterior.

Fechar a janela do aplicativo apenas a esconde, mantendo o serviço em segundo plano. Abra o atalho novamente para mostrar a janela. Quando o VST estiver fechado, a tela do celular fica acinzentada e impede comandos; ao reabrir o VST, o celular autorizado volta a controlar sem novo PIN. Para revogar o celular, abra CELULAR / QR no VST e clique duas vezes em ESQUECER CELULAR.

Na primeira abertura, permita acesso na janela do Firewall do Windows para a rede usada pelo ponto de acesso. Para o link público, o notebook e o celular precisam de internet e a configuração individual do portal deve ser instalada no notebook. Sem essa configuração, o controle local continua funcionando sem internet. Cada notebook recebe um identificador, uma chave SSH e uma porta exclusivos; o PIN e a sessão valem apenas para o notebook correspondente.

Para desenvolver: `python -m unittest discover -s tests` e `python app.py`. Para empacotar: `build.ps1`.
