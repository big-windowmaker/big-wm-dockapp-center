# 02 · Interface

| Window Maker (X11) | wlmaker (Wayland) |
|---|---|
| ![Cubo em teste no X11](capturas/teste.png) | ![Galeria no wlmaker](capturas/wlmaker.png) |

## Comparação com a referência

Mantido da janela de preferências do GNUstep: "Mostrar todos" no canto superior esquerdo,
galeria horizontal em moldura rebaixada com barra de rolagem, molduras com título, ícone e
versão embaixo à esquerda, descrição e autores à direita, ação no rodapé à direita.

Diferente, de propósito: categoria, filtro, contagem e busca na barra superior; botões de teste
e de ampliação 2× sob a prévia; o rodapé tem o destino, o lugar e o início com a sessão; não há
"Aplicar", porque cada botão age na hora. A barra de título é a da sessão.

A janela abre com cerca de 720 × 530 e se usa inteira em 800 × 600.

## Navegação

- Ctrl+F vai para a busca. Digitar o nome exato de um programa já o seleciona.
- Na galeria, setas, Home e End mudam a seleção; a roda do mouse percorre a fila.
- Todo botão tem tecla de acesso, única em inglês, português e espanhol
  (`tests/check-mnemonics.py`). Em português: Alt+T testa, Alt+A adiciona, Alt+R remove,
  Alt+Z desfaz, Alt+I instala, Alt+D desinstala, Alt+U localiza ou move.
- Selecionar não executa nem instala nada.
- Esc fecha diálogos e o mapa.

## Acessibilidade

Com o Orca 51.2: controles, itens da galeria e do mapa têm nome; "adicionado", "removido" e os
erros são falados quando acontecem. A primeira conferência olhou só a árvore de acessibilidade e
não percebeu que o Orca dizia apenas "ícone"; os dois defeitos foram corrigidos.

## Traduções

Inglês, português do Brasil e espanhol, 436 mensagens cada, sem pendência.

## Verificado

| Item | Resultado |
|---|---|
| Tema claro, tema escuro, escala 1× e 2× | passou |
| 800 × 600, 1024 × 768, 1280 × 800 | passou |
| 1366 × 768 | não executado |
| Textos longos em português | passou, depois de a mensagem de estado ocupar duas linhas |
| Só com o teclado | passou |
| Orca | passou |
