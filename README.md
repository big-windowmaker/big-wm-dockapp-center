<p align="center">
  <img src="data/big-wm-dockapp-center.svg" width="96" alt="Ícone da Central de DockApps">
</p>

<h1 align="center">Central de DockApps</h1>

<p align="center">
  <b>Veja o dockapp funcionando antes de usá-lo e ponha-o no Dock ou no Clip com um botão.</b><br>
  X11 (Window Maker) e Wayland (wlmaker). Parte do <a href="https://github.com/big-windowmaker">Big WindowMaker</a>.
</p>

<p align="center">
  <a href="https://github.com/big-windowmaker/big-wm-dockapp-center/actions/workflows/ci.yml"><img src="https://github.com/big-windowmaker/big-wm-dockapp-center/actions/workflows/ci.yml/badge.svg?branch=main" alt="CI"></a>
  <a href="https://github.com/big-windowmaker/big-wm-dockapp-center/releases/latest"><img src="https://img.shields.io/badge/vers%C3%A3o-0.2.1-informational" alt="Versão 0.2.1"></a>
  <img src="https://img.shields.io/badge/licen%C3%A7a-GPL--2.0--or--later-blue" alt="Licença GPL-2.0-or-later">
  <img src="https://img.shields.io/badge/sess%C3%B5es-X11%20%7C%20Wayland-555" alt="X11 e Wayland">
  <img src="https://img.shields.io/badge/GTK-3-4a86cf" alt="GTK 3">
</p>

<p align="center">
  <img src="docs/capturas/cubo.gif" width="860" alt="Animação: a busca encontra o Cubo 3D da CPU, o cubo gira no quadro da Prévia, o mapa do Clip abre, o lugar entre o navegador e o gerenciador de arquivos é escolhido e o cubo aparece ali, com os vizinhos afastados">
</p>
<p align="center"><sub>Procurar, testar no quadro, escolher o lugar no mapa e adicionar. Os vizinhos abrem espaço.</sub></p>

## 📑 Sumário

- [O que é](#-o-que-é) · [Dados gerais](#-dados-gerais) · [Capturas](#-capturas)
- [Instalar](#-instalar) · [Dependências](#-dependências) · [Usar](#-usar) · [Teclado](#%EF%B8%8F-teclado)
- [Os dockapps](#-os-dockapps) · [Ajuda e problemas](#-ajuda-e-problemas)
- [Compilar](#-compilar) · [O código](#-o-código) · [Documentação](#-documentação)
- [Contribuir](#-contribuir) · [Créditos](#-créditos) · [Licença](#-licença) · [In English](#-in-english)

## ✨ O que é

Dockapps são programas de 64 × 64 pixels que moram no Dock ou no Clip: relógios, medidores, volume, clima. A Central
reúne todos os do Big WindowMaker numa janela só.

| | Área | O que faz |
|---|---|---|
| 🖼️ | **Galeria e busca** | Mostra cada dockapp com imagem, nome e categoria. A busca aceita nome, uso ou pacote, com ou sem acento. |
| ▶️ | **Teste ao vivo** | O programa de verdade roda dentro da janela, isolado: não toca no Dock, na rede nem nos seus arquivos. **2×** mostra o dobro do tamanho. |
| 🎭 | **Demonstração** | Os que dependem de bateria, sensor ou música rodam com dados inventados, e a tela diz isso. |
| 📍 | **Mapa do Dock e do Clip** | Escolha o lugar, também entre dois ícones: os vizinhos abrem espaço. |
| ✅ | **Adicionar, mover e remover** | Sem reiniciar o gerenciador de janelas, com **Desfazer** e com a escolha de iniciar ou não com a sessão. |
| ⚙️ | **Configurar** | Opções como latitude, fuso e aeroporto numa janela; a cópia em uso reinicia com o valor novo. |
| 📦 | **Instalar e desinstalar** | Pelo instalador do sistema, com a sua senha. O que a sessão exige não é desinstalado. |
| 🏗️ | **134 do código-fonte** | Dockapps que nenhum pacote traz: a Central baixa, confere e compila isolado, só para você, sem senha. |
| 🔁 | **Mais de uma cópia** | **Adicionar outro** põe o mesmo dockapp de novo, no Dock ou no Clip. |
| 🧩 | **Dockapps próprios** | Um programa, o código-fonte baixado da internet, um `.desktop` ou um pacote seu entra em **Meus dockapps**. Nada roda antes de você testar ou adicionar. |
| 🌗 | **Claro e escuro** | Segue o tema do Big WindowMaker. |

## 📊 Dados gerais

| | |
|---|---|
| **Comando** | `big-wm-dockapp-center` |
| **Pacotes** | `big-wm-dockapp-center` (o aplicativo) e `big-wm-dockapp-catalog` (a lista, que o menu e o login também leem) |
| **Versão** | 0.2.1 ([mudanças](CHANGELOG.md), [Releases](https://github.com/big-windowmaker/big-wm-dockapp-center/releases)) |
| **Sistema** | Big WindowMaker, BigLinux e Manjaro, `x86_64` |
| **Sessões** | Window Maker (X11) e wlmaker (Wayland), com ou sem XWayland |
| **Catálogo** | 190 programas: 56 de 48 pacotes (46 rodam no X11, 41 pelo XWayland e 10 são nativos do wlmaker) e 134 compilados do código-fonte |
| **Teste no quadro** | dos pacotes, 26 ao vivo, 27 com dados de demonstração e 3 só em imagem |
| **Feito em** | C, GTK 3, cairo e libwayland-server |
| **Idiomas** | português do Brasil, espanhol e inglês |
| **Leve** | 13,8 MiB de memória, nenhum uso de CPU com a janela parada e nada em execução depois de fechada |
| **Rápido** | reabre em 237 ms no X11 e 158 ms no wlmaker, numa máquina virtual com 2 processadores ([medições](docs/07-validacao.md#desempenho)) |

> [!NOTE]
> A Central foi testada em laboratório e em máquina virtual, com login real nas duas sessões. Falta o uso em computadores
> de verdade, com bateria, placa de som e dois monitores no X11.

## 📸 Capturas

<p align="center">
  <img src="docs/capturas/galeria.png" width="784" alt="A Central com a galeria de relógios, a prévia do Relógio, calendário e agenda, a descrição, os autores, o pacote e os botões Detalhes, Configurar e Adicionar ao Clip">
  <br><sub>☀️ A galeria em cima; embaixo, a prévia e a ficha do dockapp escolhido.</sub>
</p>

<p align="center">
  <img src="docs/capturas/escuro.png" width="784" alt="A mesma janela no tema escuro">
  <br><sub>🌙 No tema escuro.</sub>
</p>

| ▶️ Testar | 📍 Escolher o lugar |
|---|---|
| <img src="docs/capturas/teste.png" alt="O Cubo 3D da CPU girando no quadro da Prévia, com o botão Parar teste"> | <img src="docs/capturas/mapa.png" alt="O mapa do Clip com três ícones e os lugares livres em volta deles"> |

| ✅ No Clip | ⚙️ Configurar |
|---|---|
| <img src="docs/capturas/adicionado.png" alt="O cubo no Clip, entre dois ícones, e na janela o aviso Cubo 3D da CPU está no Clip, com os botões Localizar ou mover e Remover do Clip"> | <img src="docs/capturas/configurar.png" alt="A janela de opções do Nascer e pôr do sol, com latitude e longitude"> |

| 🔎 Detalhes | 🧩 Dockapp próprio |
|---|---|
| <img src="docs/capturas/detalhes.png" alt="A janela Detalhes do cubo: licença, página do projeto, comando, pacote, versão, tamanho, dependências e sessões"> | <img src="docs/capturas/proprio.png" alt="A janela Adicionar um dockapp local, com arquivo, nome, argumentos, ícone, categoria e sessão"> |

<p align="center">
  <img src="docs/capturas/wlmaker.png" width="784" alt="A Central no wlmaker, com um relógio que está no Dock escolhido e os botões Localizar ou mover e Remover do Dock">
  <br><sub>🖥️ No wlmaker (Wayland), com um relógio que já está no Dock.</sub>
</p>

## 📥 Instalar

### Pelos pacotes desta página

Baixe e confira os dois pacotes da [última versão](https://github.com/big-windowmaker/big-wm-dockapp-center/releases/latest):

```sh
endereco=https://github.com/big-windowmaker/big-wm-dockapp-center/releases/download/v0.2.1
curl -fLO "$endereco/big-wm-dockapp-center-0.2.1-1-x86_64.pkg.tar.zst"
curl -fLO "$endereco/big-wm-dockapp-catalog-0.2.1-1-any.pkg.tar.zst"
curl -fLO "$endereco/SHA256SUMS"
sha256sum -c SHA256SUMS
sudo pacman -Syu
sudo pacman -U ./big-wm-dockapp-*.pkg.tar.zst
```

Abra pelo menu de aplicativos, em **Central de DockApps**, ou com `big-wm-dockapp-center`.

> [!IMPORTANT]
> Para **pôr, mover e remover** dockapps, a Central precisa de um gerenciador de janelas que aceite a mudança com a
> sessão aberta: `windowmaker` `1:0.96.0.r130.g558e67f-32` ou `wlmaker` `1:0.8.r96.g5576886-35` (`-37` para mais de uma cópia), do
> [Big WindowMaker](https://github.com/big-windowmaker/packages), ou mais novos. Confira com
> `pacman -Q windowmaker wlmaker` e, depois de atualizar, saia e entre na sessão. Se o `pacman -Syu` ainda não trouxe essas versões, a galeria, o teste e a instalação já
> funcionam, e a Central avisa que o Dock não pode ser mudado.

### Remover

```sh
sudo pacman -Rn big-wm-dockapp-center big-wm-dockapp-catalog
```

Onde o `big-wm-session` já depende da Central, ela faz parte da sessão e o pacman recusa a remoção. Os dockapps que você pôs no Dock e no Clip continuam lá. As suas escolhas ficam em `~/.config/big-wm/dockapps.ini`.

## 📚 Dependências

O pacman instala todas as obrigatórias.

| Pacote | Para quê |
|---|---|
| `gtk3`, `glib2`, `gdk-pixbuf2`, `cairo`, `pango`, `at-spi2-core` | a janela e os leitores de tela |
| `libx11`, `libxcb`, `wayland` | falar com o Window Maker e com o wlmaker, e o quadro do teste |
| `bubblewrap` | isolar o dockapp em teste |
| `xorg-xwayland` | testar os dockapps do X11 |
| `dbus`, `python`, `python-gobject` | os serviços inventados das demonstrações: música, bandeja, pendrive |
| `bash`, `pacman`, `libarchive`, `curl` | baixar um pacote só para o teste e compilar do código-fonte, sem instalar o compilador |
| `glibc`, `hicolor-icon-theme` | base e ícone |
| `big-wm-dockapp-catalog` | a lista e as imagens dos dockapps |

| Opcional | Para quê |
|---|---|
| `pamac-gtk` | instalar e desinstalar pela Central |
| `pipewire-pulse` | testar os dockapps de volume |
| `windowmaker`, `wlmaker` do Big WindowMaker | pôr, mover e remover no Dock e no Clip |
| `big-wm-session` | a entrada em Configurações e os dockapps no login |

Para compilar: `git`, `meson`, `gettext`, `glib2-devel` e `wayland-protocols`; para os testes do pacote,
`desktop-file-utils`. A lista completa está no [PKGBUILD](pkgbuild/PKGBUILD).

## 🚀 Usar

1. **Procure.** Digite o nome ou o uso, como `cubo` ou `bateria`, ou escolha uma categoria. O segundo filtro separa os
   instalados, os em uso, os favoritos e os seus.
2. **Teste.** **Testar aqui** liga o dockapp no quadro. Clique nele, use a roda e veja como responde. **Parar teste**
   encerra tudo. Se o pacote não está instalado, a Central mostra o tamanho, pede confirmação e o baixa
   só para o teste.
3. **Escolha o lugar.** Dock ou Clip, e depois **Primeiro lugar livre** para abrir o mapa. Clicar num ícone põe o dockapp
   no lugar dele e afasta os vizinhos.
4. **Adicione.** **Adicionar ao Clip** (ou ao Dock). **Iniciar com a sessão** decide se ele volta no próximo login.
5. **Mude de ideia.** **Localizar ou mover…** mostra onde ele está, **Remover** tira só o ícone e **Desfazer** volta atrás.

**Desinstalar pacote…** tira o programa do sistema, para todos os usuários, e diz antes o que mais sai junto.

Para um programa seu: **Mais → Adicionar dockapp local…**, com o arquivo e um nome. Ele fica em **Meus dockapps**.

Baixou o código-fonte de um dockapp, por exemplo do [dockapps.net](https://www.dockapps.net/)? Escolha o próprio `.tar.gz` ali
mesmo: a Central compila, mostra o programa que saiu e o cadastra.

A página **[big-windowmaker.github.io/dockapps](https://big-windowmaker.github.io/dockapps/)** tem todos eles com imagem e
download; **Instalar pela Central** abre a janela no dockapp escolhido.

## ⌨️ Teclado

| Tecla | O que faz |
|---|---|
| <kbd>Ctrl</kbd>+<kbd>F</kbd> | vai para a busca |
| <kbd>↓</kbd> na busca | vai para o que foi encontrado |
| <kbd>Alt</kbd>+<kbd>T</kbd> | liga e para o teste |
| <kbd>Alt</kbd>+<kbd>U</kbd> | abre o mapa |
| <kbd>Alt</kbd>+<kbd>A</kbd> / <kbd>Alt</kbd>+<kbd>R</kbd> | adiciona / remove |
| <kbd>Alt</kbd>+<kbd>Z</kbd> | desfaz |
| <kbd>Alt</kbd>+<kbd>L</kbd> / <kbd>Alt</kbd>+<kbd>G</kbd> | detalhes / configurar |
| <kbd>Ctrl</kbd>+<kbd>W</kbd> ou <kbd>Ctrl</kbd>+<kbd>Q</kbd> | fecha |

Segure <kbd>Alt</kbd> para ver a letra de cada botão. O leitor de tela Orca lê a galeria, a ficha e os avisos.

## 🧭 Os dockapps

| Categoria | Programas |
|---|---|
| 🕒 **Relógios e calendário** | `big-wm-clock-calendar`, `wmclock`, `wmCalClock`, `wmtime`, `wmclockmon`, `wmtz`, `pclock`, `minicontrol`, `wlmclock`, `wlmcalclock` |
| 🖥️ **Sistema** | `wmcpuload`, `wmcube`, `wmcpufreq`, `wmmon`, `wmtop`, `wmmemload`, `wmfsm`, `wmgtemp`, `wmcore` ✚, `wmmisc` ✚, `wlmcpugraph`, `wlmmemgraph` |
| 🌐 **Rede e energia** | `wmnet`, `wmwifi`, `wmbattery`, `wmapmload`, `wmifinfo` ✚, `wlmnetgraph`, `wlmbattery` |
| 🔊 **Som e música** | `wmpulsemixer`, `wmix`, `wmusic`, `wlmmixer` |
| 🌤️ **Clima e céu** | `wmweather`, `wmsun`, `wmmoonclock`, `wmglobe` |
| 🧰 **Ferramentas** | `wmsystemtray`, `big-wm-tray`, `big-wm-tabbed-dock-dockapp`, `wmcliphist`, `wmcalc`, `wmpager`, `minidock`, `wmudmount`, `mount.app`, `wmshutdown`, `wmake-zones`, `wmake-zones-wl`, `big-keyboard-dockapp`, `wmwork` ✚, `cnslock` ✚ |
| 👀 **Diversão** | `wmeyes`, `wlmeyes`, `wmMatrix` ✚, `wmtictactoe` ✚ |

✚ Extras do [window-maker/dockapps](https://github.com/window-maker/dockapps): não vêm na ISO, instale pela Central. Precisam
do `big-dockapps` 20260412-18 ou mais novo no repositório [`[big-wm]`](https://github.com/big-windowmaker/repo#ativar);
antes dele, **Instalar** diz que nenhum repositório tem o pacote. O
[catálogo](docs/01-catalogo.md#o-repositório-window-makerdockapps) conta quais ficaram de fora e por quê.

Os que começam com `wlm`, o `big-wm-tray` e o `wmake-zones-wl` são nativos do Wayland e só aparecem no wlmaker.

### 🏗️ Do código-fonte

<details>
<summary>Os 134 que a Central baixa e compila</summary>

| Categoria | Programas |
|---|---|
| 🕒 Relógios e calendário | `asbeats`, `astime`, `hvclock`, `lalcal`, `washerDryer`, `wmBinClock`, `wmblueclock`, `wmCalClockKbd`, `wmCalendar`, `wmep8`, `wmHexaClock`, `wmitime`, `wmstopwatch`, `wmtimer` |
| 🖥️ Sistema | `allin1`, `asmem`, `asmon`, `bubblefishymon`, `cputnik`, `wmacpi`, `wmapcups`, `wmAppKill`, `wmarchup`, `wmbatteries`, `wmbluecpu`, `wmbubble`, `wmc2d`, `wmcms`, `wmcoremap`, `wmcpu`, `wmcpumon`, `wmdiskmon`, `wmdl`, `wmfan`, `wmfire`, `wmforkplop`, `wmfu`, `wmgpumon`, `wmHBattery`, `wmlaptop`, `wmlenovo`, `wmload`, `wmmemfree`, `wmmemmon`, `wmpixeltemp`, `wmpower`, `wmscript`, `wmsm`, `wmSMPmon`, `wmsysmon`, `wmtemp`, `wmupmon`, `wmvolt` |
| 🌐 Rede e energia | `btdockapp`, `wmbiff`, `wmbluetooth`, `wmdonkeymon`, `wmDownload`, `wmdropbox`, `wmget`, `wmHGmail`, `wmifs`, `wminet`, `wmjmail`, `wmnd`, `wmnetload`, `wmping`, `wmpop3`, `wmpop3lb`, `wmppp`, `wmqstat`, `wmvpn`, `wmwave`, `wmXName` |
| 🔊 Som e música | `AlsaMixer.app`, `Mixer.app`, `PulseMixer.app`, `wmcdplay`, `wmmp3`, `wmpmixer`, `wmpwvol`, `wmtube` |
| 🌤️ Clima e céu | `dwgo`, `Temperature.app`, `wmfrog`, `wmJupiter`, `wmSolar`, `wmSpaceWeather`, `wmufo`, `wmweather+` |
| 🧰 Ferramentas | `docker`, `fookb`, `paginator`, `peksystray`, `wmalauncher`, `wmbright`, `wmbrightness`, `wmcp`, `wmdia`, `wmempty`, `wmfelica`, `wmkeys`, `wmpasman`, `wmpinboard`, `wmressel`, `wmstickynotes`, `wmsystray`, `wmtext`, `wmwebcam`, `wmxres`, `XScreenSaver.App` |
| 👀 Diversão | `minichess`, `wmbio`, `wmcellauto`, `wmchaosgame`, `wmcirno`, `wmdots`, `wmfortune`, `wmframepic`, `wmhikikomori`, `wmjulia`, `wmlife`, `wmMand`, `wmomikuzi`, `wmpal`, `wmpuzzle`, `wmquincunx`, `wmrandwalk`, `wmsweeper`, `wmtetris`, `wmtunlo`, `wmxss` |

</details>

São programas antigos, escritos por muita gente; o [catálogo](docs/01-catalogo.md#do-código-fonte) diz de onde vem cada um e a
[instalação](docs/05-instalacao.md#do-código-fonte), o que fica isolado e o que não.

## 🆘 Ajuda e problemas

| O que aparece | O que fazer |
|---|---|
| "Saia da sessão e entre de novo…" | A sessão aberta ainda usa o gerenciador de janelas de antes da atualização. Se o aviso continuar depois do login, atualize o `windowmaker` ou o `wlmaker` ([versões](#pelos-pacotes-desta-página)). |
| "Não compilou…" | **O que ele disse** mostra o registro. O programa pode depender de algo que não existe mais. |
| O dockapp não cabe onde você quer | Escolha outro lugar no mapa, ou deixe em **Primeiro lugar livre**. |
| "Este computador não tem bateria" (ou sensor, ou Wi-Fi) | O teste mostra dados inventados. O programa não funciona sem o aparelho. |
| O pacote não é encontrado | Atualize a lista com `sudo pacman -Syu`. Alguns dockapps vêm do repositório [`[big-wm]`](https://github.com/big-windowmaker/repo#ativar). |
| **Instalar** diz que falta o instalador | Instale o `pamac-gtk`. |
| **Desinstalar pacote…** diz que não pode | O pacote faz parte da sessão ou outro precisa dele. Remova só o ícone. |
| Quero de volta o volume e a música do Dock | **Mais → Restaurar volume e música no Dock**; eles voltam no próximo login. |

Achou um defeito? [Abra uma issue](https://github.com/big-windowmaker/big-wm-dockapp-center/issues) com a sessão (X11 ou
Wayland), o nome do dockapp e a saída de `big-wm-dockapp-center` no terminal.

## 🔧 Compilar

```sh
git clone https://github.com/big-windowmaker/big-wm-dockapp-center.git
cd big-wm-dockapp-center
meson setup build --prefix=/usr
meson compile -C build
meson test -C build
sudo meson install -C build
```

**Pacote do Arch e do Manjaro.** O [PKGBUILD](pkgbuild/PKGBUILD) compila a tag da versão. `DOCKAPP_CENTER_SOURCE` troca a
fonte, por exemplo pela cópia local (só entra o que já foi para um commit):

```sh
cd pkgbuild
DOCKAPP_CENTER_SOURCE="git+file://$PWD/.." makepkg -si
```

## 🧱 O código

| Caminho | O que é |
|---|---|
| `catalog/dockapps.desktop.in` | o catálogo; os campos estão descritos em `src/catalog.h` |
| `catalog/sources.desktop.in` | os dockapps compilados do código-fonte |
| `catalog/previews/` | a imagem de cada dockapp |
| `src/window.c`, `picker.c`, `details.c`, `local.c` | a interface |
| `src/preview.c`, `stage.c`, `preview-init.c` | o teste: um compositor Wayland mínimo dentro da janela e o isolamento com `bubblewrap` |
| `src/session*.c` | o Dock e o Clip: propriedades X no Window Maker, `zwlmaker_dock_control_v1` no wlmaker |
| `src/packages.c`, `fetch.c`, `fetch-package.sh` | o que o pacman sabe, e baixar um pacote só para o teste |
| `src/source.c`, `data/build/` | baixar, conferir e compilar o código-fonte, isolado |
| `src/store.c` | favoritos e `~/.config/big-wm/dockapps.ini`, que os scripts da sessão também leem |
| `data/demo/` | os dados inventados das demonstrações |

## 📖 Documentação

| | |
|---|---|
| [Diagnóstico](docs/00-diagnostico.md) e [catálogo](docs/01-catalogo.md) | o ponto de partida e o que entrou na lista |
| [Interface](docs/02-interface.md) | as decisões da janela |
| [Prévia](docs/03-previa.md) | como o teste funciona e o que fica isolado |
| [Dock e Clip](docs/04-dock-clip.md) | como a Central conversa com cada gerenciador |
| [Instalação](docs/05-instalacao.md) | pacotes, autorização e falhas |
| [Integração](docs/06-integracao.md) | o menu, o login e como voltar atrás |
| [Validação](docs/07-validacao.md) e [matriz](docs/matriz-de-testes.csv) | o que foi testado, com os números |

## 🤝 Contribuir

Um dockapp novo entra com uma seção em `catalog/dockapps.desktop.in` (de pacote) ou `catalog/sources.desktop.in` (do
código-fonte) e uma imagem de 64 × 64 em
`catalog/previews/ID.png`; `meson test` confere os dois. `tools/check-coverage.py` acusa um pacote do `big-dockapps` fora
do catálogo e um do catálogo fora da lista da ISO.

Traduções ficam em `po/`. Depois de mudar um texto do programa, rode `meson compile -C build big-wm-dockapp-center-update-po`.

## 🙏 Créditos

- **Melhorias de 2026:** [Rafael Ruscher](https://github.com/ruscher) ([rruscher@gmail.com](mailto:rruscher@gmail.com)),
  criador e mantenedor da Central de DockApps no Big WindowMaker.
- **Mantenedor dos pacotes:** Barnabé Di Kartola.
- **Os dockapps** são dos seus autores; a Central mostra os nomes, a licença e a página de cada um. Boa parte vem do
  [window-maker/dockapps](https://github.com/window-maker/dockapps).
- **[Window Maker](https://www.windowmaker.org/)**, de Alfredo Kojima, Dan Pascu e colaboradores, e
  **[wlmaker](https://github.com/phkaeser/wlmaker)**, de Philipp Kaeser, pelo Dock e pelo Clip.
- A janela segue o desenho das Preferências do Sistema do **NeXTSTEP** e do **[GNUstep](https://www.gnustep.org/)**.

## 📄 Licença

[GPL-2.0-or-later](LICENSE). As imagens de `catalog/previews/` mostram programas que mantêm as suas próprias licenças.

## 🌎 In English

**DockApp Center** finds, tries and places the dockapps of [Big WindowMaker](https://github.com/big-windowmaker), on X11
(Window Maker) and Wayland (wlmaker). Each dockapp runs live inside the window, in a sandbox, before you use it. A map of
the Dock and the Clip then lets you pick its place, also between two icons, without restarting the window manager. It also
installs and uninstalls packages through the system's installer, builds 134 more dockapps from their source in a sandbox, and
accepts your own, as a program or as a source archive.

Download both packages from the [latest release](https://github.com/big-windowmaker/big-wm-dockapp-center/releases/latest),
check them with `sha256sum -c SHA256SUMS` and install them with `sudo pacman -U ./big-wm-dockapp-*.pkg.tar.zst`. Changing
the Dock needs the `windowmaker` or `wlmaker` package of Big WindowMaker. The interface is available in English, Brazilian
Portuguese and Spanish. 2026 improvements by **Rafael Ruscher** (rruscher@gmail.com).
