# 08 · Entrega

A Central abre, testa dockapps no próprio quadro e os põe, move e remove do Dock e do Clip nas duas
sessões. A prova do cubo passou de ponta a ponta numa máquina virtual com login real.

## Catálogo

49 programas em 44 fichas e 41 pacotes: 39 rodam no X11, 35 pelo XWayland e 10 são nativos do
wlmaker. O teste é ao vivo em 21, com dados de demonstração em 27 e só a imagem em 1.

## Compilar, instalar e abrir

```sh
meson setup build && meson compile -C build && meson test -C build
cd pkgbuild && makepkg -s       # gera a Central e o catálogo
sudo pacman -U ./*.pkg.tar*     # com os pacotes da tabela abaixo
big-wm-dockapp-center
```

Saia e entre na sessão depois de instalar. No menu: Configurações > Central de DockApps. Para
desfazer, siga "Voltar atrás" em [06](06-integracao.md).

## Commits

| Repositório | Ramo | Commits |
|---|---|---|
| big-wm-dockapp-center | `dev-ruscher` | `29f4933` a `0afbed1`, mais esta documentação |
| packages | `feat/dockapp-center` | `3a46bb5`, `9458e70`, `a5ef39d`, `cf5a8e9`, `a88250b` |
| big-wm | `feat/dockapp-center` | `916bfe3`, `0894063`, `26f7f56` |
| repo | `feat/dockapp-center` | `8217844` |
| build-iso | `feat/dockapp-center` | `48d8c71` |
| iso-profiles | `feat/dockapp-center` | `174d51b` |

Pacotes: `big-wm-dockapp-center` e `big-wm-dockapp-catalog` 0.1.0-1, `windowmaker` -31, `wlmaker`
-34, `big-dockapps` 20260412-17 e `big-wm` 1.4.2.r7.

## Critérios

| Critério | Situação |
|---|---|
| Repositório próprio, executável e pacote com o nome combinado | atendido |
| Prova do cubo nas duas sessões e com um nativo | atendido |
| Catálogo cobre o inventário, a ISO e o `big-dockapps` | atendido, com teste |
| Teste isolado e sem sobras | atendido |
| Dock e Clip sem reiniciar o gerenciador | atendido |
| Volta no login, uma vez e no mesmo lugar | atendido |
| Instalação com autorização e falhas explicadas | atendido |
| Menu migrado e reversível | atendido |
| Compila e roda sem `docs/` | atendido |
| ISO com a Central | mudança pronta; imagem não gerada |

## Pendências

- Testar em computador físico, com bateria e placa de som.
- Dois monitores e mudança de escala no X11.
- Gerar a ISO depois que os pacotes estiverem publicados.
- O repositório da Central precisa ser público antes da publicação do `big-wm`.

Não oferecido: arrastar da galeria para o Dock. Os gerenciadores de janelas não recebem esse
arrasto; o mapa cumpre o papel.
