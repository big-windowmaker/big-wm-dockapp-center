# 05 · Instalação

A janela roda sem privilégios. Instalar e desinstalar abrem o `pamac-installer`, que mostra a
transação e pede a senha pelo polkit. Depois a Central relê o banco local do pacman e diz o que
de fato aconteceu; ela não acredita no código de saída.

## Desinstalar

A confirmação lista os ícones em uso, que saem junto. Quando outro pacote precisa daquele, a
Central explica e não abre o instalador: `wmclock`, `wmcpuload`, `wmmemload` e os demais que o
`big-wm-session` exige só podem ser retirados do Dock. Os nativos do wlmaker são parte da sessão.

## Dockapp próprio

"Mais > Adicionar dockapp local…" aceita um executável, um arquivo de código-fonte, um `.desktop` ou um pacote.

- Nada é executado ao escolher o arquivo. A ficha mostra caminho e argumentos e o cadastro vai para
  "Meus DockApps".
- Um programa importado roda na prévia isolada. Para ir ao Dock a Central pergunta uma vez se ele
  pode rodar fora dela.
- Os argumentos ficam separados; não há shell no caminho.
- "Esquecer" apaga o cadastro e mantém o arquivo.

## Do código-fonte

O mesmo caminho serve ao botão Instalar dos 134 do catálogo e a um arquivo baixado pelo usuário
(`data/build/dockapp-install` e `dockapp-build`):

1. O arquivo é baixado e conferido pelo SHA-256 do catálogo, quando há um.
2. O que falta para compilar (compilador, cabeçalhos, GTK 2) é baixado dos repositórios do sistema, com a assinatura
   conferida, para uma pasta temporária. Nada disso é instalado, e nenhuma senha é pedida.
3. A compilação roda no `bubblewrap`, sem rede e sem a pasta pessoal. Só enxerga o código e a pasta de saída.
4. O resultado vai para `~/.local/share/big-wm/dockapps/ID`: o programa, os arquivos dele e o LEIA-ME.
5. "Desinstalar" apaga essa pasta. As preferências do programa ficam.

A versão anterior só sai quando a nova está pronta: uma compilação que falha, é cancelada ou é cortada por falta de energia
devolve o que havia (`tests/test-install.sh`). A compilação para depois de 15 minutos, e o botão Cancelar a encerra antes.

Programas de 1999 a 2010 esperam um compilador da época. `data/build/compiler` repõe o que eles contam encontrar: protótipos
implícitos, `gtk-config`, `linux/videodev.h` sobre a `libv4l`. O código em si não é alterado.

**O que isso não garante.** O isolamento vale para a compilação e para o teste. No Dock, o programa roda como qualquer outro
do usuário; a Central avisa isso antes de instalar. Se a compilação falha, o botão "O que ele disse" abre o registro
(`~/.cache/big-wm-dockapp-build.log`).

Um endereço `big-wm-dockapp:ID` abre a Central com o dockapp escolhido. Ele nunca instala nem executa nada sozinho, e não
muda nada enquanto uma pergunta da Central espera resposta.

## Verificado

| Cenário | Resultado |
|---|---|
| Desinstalar e instalar pela Central, pacote a pacote | ver `matriz-de-testes.csv` |
| Autorização recusada | passou: nada muda, mensagem clara |
| Cancelado no instalador | passou |
| Repositório ou lista ausente | passou |
| Assinatura ausente | passou: recusado |
| Disco sem espaço | passou: recusado |
| Trava do pacman deixada por outro programa | passou: o pamac resolve |
| Trava do pacman em uso | passou: o pamac espera e conclui quando a trava sai |
| Componente essencial | passou: bloqueado, com o motivo |
| Dockapp próprio com espaços e acentos no caminho | passou |
| Arquivo movido depois do cadastro | passou: a ficha avisa |
| Pacote local importado | passou |
| Os 134 do código-fonte: baixar, conferir, compilar e desenhar, um a um | passou |
| `wmdl-1.4.1.tar.gz` e `wmwebcam-0.3.5.tar.gz` do dockapps.net, como arquivo local | passou; `wmwebcam` sem câmera para mostrar |
| Código-fonte até o Dock e de volta: instalar, testar, adicionar, adicionar outro, remover os dois, adicionar de novo | passou no X11 e no wlmaker |
