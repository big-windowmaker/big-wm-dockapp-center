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
usuário no menu ficam.

## Atualizar

```sh
sudo pacman -U ./*.pkg.tar.zst     # na pasta com o conjunto
```

Saia e entre na sessão. Enquanto isso não é feito, o gerenciador antigo segue em execução.

## Voltar atrás

Instale os `big-wm`, `windowmaker` e `wlmaker` anteriores com `pacman -U` e remova
`big-wm-dockapp-center` e `big-wm-dockapp-catalog`. O item da Central continua no menu e não abre
nada: apague-o no editor de menus. Um dockapp X11 posto no wlmaker pela Central deixa um lugar vazio na
versão antiga.

## Verificado

| Cenário | Resultado |
|---|---|
| Conta antiga, nas duas sessões: menu migrado, item pessoal mantido | passou |
| Duas migrações seguidas | passou |
| Logins repetidos não mudam nada | passou |
| Conta nova, sessão Wayland | passou |
| Conta nova, sessão X11 | passou |
| Reinstalar com a sessão aberta mantém os ícones | passou |
| Remover só a Central | recusado pelo pacman: o `big-wm-session` depende dela |
| ISO gerada com as mudanças | não executado |

Com o `wlmaker` -33 em execução, trocar os pacotes fez os lançadores do Clip sumirem até o login
seguinte. Desde o -34 não acontece.
