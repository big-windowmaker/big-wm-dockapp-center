# 04 · Dock e Clip

A Central mostra o que o gerenciador de janelas informa e pede a ele cada mudança. Ela não
escreve em `WMState`, `State.plist` nem `Dockapps.plist`.

## A extensão em cada gerenciador

| | Window Maker -32 | wlmaker -35 |
|---|---|---|
| Patch | `0042` | `Lets programs put, move and remove dock apps` e mais dois |
| Estado | propriedade `_WINDOWMAKER_DOCK_STATE` na janela raiz | eventos de `zwlmaker_dock_control_v1` |
| Pedido | `_WINDOWMAKER_DOCK_REQUEST`, com resposta | `put` e `remove`, com resultado |
| Quem inicia o programa | o Window Maker | `big-wm-dockapps --start ID` |

Com um gerenciador mais antigo a Central abre, testa e instala, mas avisa que não pode mudar o
Dock.

## Operações

| Ação | Comportamento |
|---|---|
| Adicionar | no primeiro lugar livre ou no escolhido no mapa; um ícone que esteja lá abre espaço |
| Sucesso | só depois que o ladrilho aparece; senão, "não iniciou" |
| Mover | entre Dock e Clip e entre ícones, com desfazer; sem ele ao sair de uma gaveta ou ao levar uma de várias cópias ao primeiro lugar livre |
| Remover | encerra só aquele ícone; pacote e preferências ficam; com desfazer |
| Ícone travado | pergunta antes de remover; volta travado ao desfazer |
| Segunda cópia | só no Window Maker, nos 22 programas que a aceitam |
| Clique repetido | não cria cópia: enquanto o pedido corre, os botões ficam presos |
| Sem lugar | diz que está cheio; nada muda |

Gavetas aparecem e o que está nelas pode ser retirado; adicionar a uma gaveta não é oferecido.
Arrastar da galeria para o Dock também não: nenhum dos dois gerenciadores recebe esse arrasto. O
mapa faz o mesmo com mouse e teclado.

## Início com a sessão

- **X11:** o `AutoLaunch` do próprio ícone. A escolha fica anotada em
  `~/.config/big-wm/dockapps-autolaunch`, para o login não a religar.
- **Wayland:** `Autostart` em `~/.config/big-wm/dockapps.ini`. Um item retirado entra em `Removed`
  e só volta quando recolocado.

A bandeja nativa tem início próprio e ignorava essa opção: desligada na Central, voltava no login
seguinte. Corrigido em `big-wm-tray`, com teste.

## Verificado por programa

`matriz-de-testes.csv` traz cada variante. O ciclo foi: Dock, Clip, mudar de lugar, voltar ao
Dock, remover, adicionar, sair e entrar, remover, sair e entrar.

| Sessão | Resultado |
|---|---|
| X11 | 44 de 46; `wmbattery` e `wmix` não iniciam sem bateria e sem placa de som |
| wlmaker com XWayland | 49 de 51, com as mesmas duas exceções |
| wlmaker sem XWayland | 10 de 10 |

Depois do login cada item voltou uma vez e no mesmo lugar.

No X11, um ícone em execução só sai do Dock ou do Clip arrastado com Alt, e o programa continua
aberto como ícone solto: é a regra do Window Maker. No wlmaker basta arrastar, e o programa encerra.
Nos dois a ficha muda na hora.

## Outros cenários

| Cenário | X11 | wlmaker |
|---|---|---|
| Entre dois lançadores | passou | passou |
| Coluna cheia | passou | passou |
| Gaveta | passou | passou |
| Ícone travado | passou | não aplicável |
| Início automático desligado | passou | passou |
| Arrastado para fora com a Central aberta | passou | passou |
| Dois monitores, monitor desligado e religado | não executado | passou |
| Mudança de escala | não executado | passou |
