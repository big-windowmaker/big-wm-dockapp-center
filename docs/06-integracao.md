# 06 · Integração

## Mudanças por repositório

| Repositório | Mudança |
|---|---|
| big-wm-dockapp-center | o programa e o catálogo |
| packages | `windowmaker` -32, `wlmaker` -35, `big-dockapps` 18 |
| big-wm | menu e login leem o catálogo; migração do menu; bandeja respeita o início com a sessão |
| repo | publica os dois pacotes novos |
| build-iso, iso-profiles | os dois pacotes na ISO; os sete dockapps extras ficam fora |

## Menu

"Configurações > Dockapps" vira "Configurações > Central de DockApps" nas duas sessões. Restaurar
volume e música e a explicação sobre dockapps X11 passaram para o "Mais" da Central.

A migração troca só o trecho que o projeto gerou, guarda uma cópia e é feita uma vez. Itens do
usuário no menu ficam. Se a Central não estiver instalada, o item continua sendo o submenu.

## Ordem para publicar

1. Central e catálogo, `big-dockapps`, `windowmaker` e `wlmaker`.
2. `big-wm`, que depende deles.
3. `repo`, `build-iso` e `iso-profiles`.

O CI do `big-wm` e o da Central leem um ao outro e o `packages`: o repositório da Central precisa
ser público antes do passo 2.

## Atualizar

```sh
sudo pacman -U ./*.pkg.tar*     # na pasta com o conjunto
```

Saia e entre na sessão. Enquanto isso não é feito, o gerenciador antigo segue em execução.

## Voltar atrás

Antes de instalar os pacotes antigos, com o seu usuário:

```sh
/usr/lib/big-wm/big-wm-menu-migrate dockapp-menu ~/GNUstep/Defaults/WMRootMenu x11
/usr/lib/big-wm/big-wm-menu-migrate dockapp-menu ~/.config/wlmaker/RootMenu.plist wlmaker
rm -f ~/.config/big-wm/migrations/dockapp-center-menu-*
```

Depois instale os `big-wm`, `windowmaker` e `wlmaker` anteriores com `pacman -U` e remova
`big-wm-dockapp-center` e `big-wm-dockapp-catalog`. Sem o primeiro passo o menu fica com uma
entrada que não abre nada. Um dockapp X11 posto no wlmaker pela Central deixa um lugar vazio na
versão antiga.

## Verificado

| Cenário | Resultado |
|---|---|
| Conta antiga, nas duas sessões: menu migrado, item pessoal mantido | passou |
| Duas migrações e uma volta | passou |
| Logins repetidos não mudam nada | passou |
| Conta nova, sessão Wayland | passou |
| Conta nova, sessão X11 | passou |
| Reinstalar com a sessão aberta mantém os ícones | passou |
| Remover só a Central | recusado pelo pacman: o `big-wm-session` depende dela |
| ISO gerada com as mudanças | não executado |

Com o `wlmaker` -33 em execução, trocar os pacotes fez os lançadores do Clip sumirem até o login
seguinte. Desde o -34 não acontece.
