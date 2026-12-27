# 00 · Diagnóstico

## Ponto de partida

Versões estudadas: Window Maker 0.96.0.r130 (-30), wlmaker 0.8.r96 (-33), big-wm 1:1.4.2,
big-dockapps 20260412 (-16), GTK 3.24, GLib 2.80 ou mais novo.

| O que existia | Onde |
|---|---|
| Lista dos dockapps e grupos | dentro do `big-wm-appmenu` (big-wm), em Python |
| Menu | "Configurações > Dockapps", um submenu gerado; cada item só iniciava o programa |
| Login no X11 | `WMState` do Window Maker e `big-wm-dockapps-autolaunch` |
| Login no Wayland | `big-wm-dockapps`, com `Dockapps.plist` e `State.plist` do wlmaker |
| Instalação | só pelo gerenciador de pacotes |

Não havia como ver um dockapp antes de iniciá-lo, nem escolher o lugar, nem retirá-lo com o
programa parado.

## O que faltava nos gerenciadores de janelas

Nenhum dos dois deixava outro programa colocar, mover ou retirar um ícone com a sessão aberta.
Editar `WMState` ou `State.plist` por fora não serve: o dono do arquivo o regrava ao sair. Por
isso a operação entrou em cada gerenciador, como extensão pequena ([04](04-dock-clip.md)).

## Riscos e o que os evita

| Risco | Prevenção |
|---|---|
| Um teste mexer no computador real | teste isolado, sem rede, sem barramento e sem a pasta pessoal ([03](03-previa.md)) |
| Perder o arranjo do usuário | só o gerenciador de janelas escreve no próprio estado; cópia do menu antes de migrar |
| Menu apontar para um programa ausente | o `big-wm-session` depende do pacote da Central; sem ela, o item volta a ser o submenu |
| Listas divergentes | um catálogo só, num pacote próprio, lido pela Central, pelo menu e pelo login |

## Escolha técnica

C com GTK 3, GLib, Cairo e Meson: já eram dependências da sessão e a janela fica em 14 MiB de
PSS. Não há daemon, banco de dados nem servidor.

## Plano executado

Prova do teste isolado, catálogo, janela, operações no Dock e no Clip, instalação, menu e
login, pacotes, validação em laboratório e em máquina virtual com login real.
