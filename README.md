# Central de DockApps

Aplicativo do [Big WindowMaker](https://github.com/big-windowmaker) para
encontrar, testar e organizar os dockapps do Dock e do Clip, nas duas sessões:
Window Maker (X11) e wlmaker (Wayland).

- **Galeria e busca** por nome, uso ou pacote.
- **Teste ao vivo** dentro da própria janela, sem tocar no Dock, na rede ou nos
  arquivos do usuário; os que dependem de hardware ou da sessão são mostrados
  com dados inventados, ou em imagem, e a tela diz qual é o caso.
- **Adicionar, localizar, mover, configurar e remover** num mapa do Dock ou do
  Clip, com opção de desfazer.
- **Instalar e desinstalar** pelo instalador do sistema.
- **Dockapps próprios**: um programa, um `.desktop` ou um pacote.

A Central precisa do Window Maker e do wlmaker do Big WindowMaker, que deixam um
programa alterar o Dock e o Clip com a sessão aberta.

## Compilar

```sh
meson setup build
meson compile -C build
meson test -C build
sudo meson install -C build
```

Dependências: GTK 3, GLib ≥ 2.80, cairo, xcb, wayland, wayland-protocols,
gettext e meson. Em execução: `bubblewrap` (o teste) e, para dockapps X11,
`xorg-xwayland`.

## O código

| Caminho | O que é |
|---|---|
| `catalog/dockapps.desktop.in` | o catálogo; os campos estão descritos em `src/catalog.h` |
| `catalog/previews/` | a imagem de cada dockapp |
| `src/window.c`, `picker.c`, `details.c`, `local.c` | a interface |
| `src/preview.c`, `stage.c`, `preview-init.c` | o teste: um compositor Wayland mínimo dentro da janela e o isolamento com `bubblewrap` |
| `src/session*.c` | o Dock e o Clip: propriedades X no Window Maker, `zwlmaker_dock_control_v1` no wlmaker |
| `src/packages.c`, `fetch.c`, `fetch-package.sh` | o que o pacman sabe, e baixar um pacote só para o teste |
| `src/store.c` | favoritos e `~/.config/big-wm/dockapps.ini`, que os scripts da sessão também leem |
| `data/demo/` | os dados inventados das demonstrações |

Um dockapp novo entra com uma seção em `catalog/dockapps.desktop.in` e uma
imagem de 64×64 em `catalog/previews/ID.png`; `meson test` confere os dois.
`tools/check-coverage.py` compara o catálogo com os pacotes e com a lista da ISO.

As decisões e os resultados dos testes estão em [`docs/`](docs/).

## Licença

GPL-2.0-or-later.
