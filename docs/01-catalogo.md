# 01 · Catálogo

Fonte única: `catalog/dockapps.desktop.in`. A compilação junta as traduções e gera
`/usr/share/big-wm-dockapps/dockapps.ini`, do pacote `big-wm-dockapp-catalog`, lido pela
Central, pelo menu e pelo login. Os campos estão descritos em `src/catalog.h`. As mudanças do
usuário ficam em `~/.config/big-wm/dockapps.ini` e nunca no arquivo do pacote.

Ao lado dele fica `sources.ini` (`catalog/sources.desktop.in`), com os dockapps que nenhum pacote traz e que a Central
compila do código-fonte. O menu e o login não o leem: depois de instalado, o dockapp passa a existir no arquivo do usuário.

## Totais dos pacotes

| | |
|---|---|
| Produtos (fichas) | 51 |
| Variantes (executáveis) | 56 |
| Pacotes | 48 |
| Variantes no X11 | 46 |
| Variantes no wlmaker pelo XWayland | 41 |
| Variantes nativas do wlmaker | 10 |
| Teste ao vivo, demonstração, só imagem | 26, 27, 3 |

## Do código-fonte

São 134. Cada um foi baixado do endereço do catálogo, compilado pelo próprio `dockapp-install` e visto no quadro da prévia
e no Window Maker. O `wmmon` com vários processadores e o `wmseti` ficaram de fora porque usam o nome de janela de outro da
lista, e o `wmdaysago`, porque não desenha nada sem um arquivo escrito à mão.

| Categoria | Programas |
|---|---|
| 🕒 Relógios e calendário | `asbeats`, `astime`, `hvclock`, `lalcal`, `washerDryer`, `wmBinClock`, `wmblueclock`, `wmCalClockKbd`, `wmCalendar`, `wmep8`, `wmHexaClock`, `wmitime`, `wmstopwatch`, `wmtimer` |
| 🖥️ Sistema | `allin1`, `asmem`, `asmon`, `bubblefishymon`, `cputnik`, `wmacpi`, `wmapcups`, `wmAppKill`, `wmarchup`, `wmbatteries`, `wmbluecpu`, `wmbubble`, `wmc2d`, `wmcms`, `wmcoremap`, `wmcpu`, `wmcpumon`, `wmdiskmon`, `wmdl`, `wmfan`, `wmfire`, `wmforkplop`, `wmfu`, `wmgpumon`, `wmHBattery`, `wmlaptop`, `wmlenovo`, `wmload`, `wmmemfree`, `wmmemmon`, `wmpixeltemp`, `wmpower`, `wmscript`, `wmsm`, `wmSMPmon`, `wmsysmon`, `wmtemp`, `wmupmon`, `wmvolt` |
| 🌐 Rede e energia | `btdockapp`, `wmbiff`, `wmbluetooth`, `wmdonkeymon`, `wmDownload`, `wmdropbox`, `wmget`, `wmHGmail`, `wmifs`, `wminet`, `wmjmail`, `wmnd`, `wmnetload`, `wmping`, `wmpop3`, `wmpop3lb`, `wmppp`, `wmqstat`, `wmvpn`, `wmwave`, `wmXName` |
| 🔊 Som e música | `AlsaMixer.app`, `Mixer.app`, `PulseMixer.app`, `wmcdplay`, `wmmp3`, `wmpmixer`, `wmpwvol`, `wmtube` |
| 🌤️ Clima e céu | `dwgo`, `Temperature.app`, `wmfrog`, `wmJupiter`, `wmSolar`, `wmSpaceWeather`, `wmufo`, `wmweather+` |
| 🧰 Ferramentas | `docker`, `fookb`, `paginator`, `peksystray`, `wmalauncher`, `wmbright`, `wmbrightness`, `wmcp`, `wmdia`, `wmempty`, `wmfelica`, `wmkeys`, `wmpasman`, `wmpinboard`, `wmressel`, `wmstickynotes`, `wmsystray`, `wmtext`, `wmwebcam`, `wmxres`, `XScreenSaver.App` |
| 👀 Diversão | `minichess`, `wmbio`, `wmcellauto`, `wmchaosgame`, `wmcirno`, `wmdots`, `wmfortune`, `wmframepic`, `wmhikikomori`, `wmjulia`, `wmlife`, `wmMand`, `wmomikuzi`, `wmpal`, `wmpuzzle`, `wmquincunx`, `wmrandwalk`, `wmsweeper`, `wmtetris`, `wmtunlo`, `wmxss` |

- `Source` traz o arquivo original ou um espelho (Gentoo, FreeBSD, Debian); do GitHub, sempre um commit fixo.
- `Sha256` acompanha todo arquivo que não é do GitHub. O GitHub gera o arquivo na hora e não garante os mesmos bytes; o
  commit no endereço é que fixa o conteúdo.
- `Needs` traz os pacotes para rodar, como `gtk2`; a Central os pede antes de baixar o código.
- Um programa GTK 2 desenha o ícone numa janela filha de outra que o gerenciador nunca mostra, e o GTK 2.18 em diante não
  desenha ali. `data/build/compiler/include/gdk/gdk.h` a torna independente e repõe as dicas dela; sem isso o ícone ficava
  vazio.
- `wmwebcam` compila e abre, mas pede uma câmera: não foi visto com uma.

## Nomes e comandos

A `libdockapp` fica de fora por ser biblioteca (`catalog/exceptions.ini`). O que não é evidente:

- `wmCalClock` (X11, pacote `wmcalclock`) e `wlmcalclock` (nativo) são programas distintos.
- `mount.app` é o programa e `mountapp`, o pacote.
- `big-wm-clock`, `big-wm-mixer` e `big-wm-systemtray` são invólucros; `Program` guarda o nome
  do programa real.
- `wmnet`, `wmpulsemixer` e `wmeyes` recebem `-w`; o comando de `wmusic -c` é um argumento só.
- A classe de janela de `minicontrol`, `minidock`, `wmudmount` e `wmshutdown` começa com
  maiúscula na segunda parte. Com a classe errada o ícone era colocado e nunca reconhecido.
- `wmweather` usa a estação de `~/.wmweatherrc`, quando o arquivo existe.

## O repositório window-maker/dockapps

O [window-maker/dockapps](https://github.com/window-maker/dockapps) tem 79 programas que o catálogo
não cobria. Cada um foi avaliado por três perguntas: compila e funciona hoje, faz algo que ainda não
temos, e tem licença que permita distribuir.

**Entraram sete**, com correções em `big-dockapps`. São extras: ficam fora da ISO e se instalam pela
Central.

| Programa | O que faz | O que foi corrigido |
|---|---|---|
| `wmcore` | cada núcleo do processador | aceita qualquer número de núcleos |
| `wmmisc` | usuários, processos e carga | lê os eventos da janela |
| `wmifinfo` | endereços da rede | muitas interfaces |
| `wmwork` | tempo por projeto | espera sem gastar CPU; registro gravado com segurança |
| `cnslock` | Caps, Num e Scroll Lock | reage à tecla em vez de perguntar sem parar |
| `wmMatrix` | a chuva de letras verdes | aparece no wlmaker; não chama o xscreensaver |
| `wmtictactoe` | jogo da velha | espera sem gastar CPU; empate não lê memória errada |

**Ficaram de fora dos pacotes.** Boa parte se instala do código-fonte, na lista acima; aqui está por que não viraram pacote:

| Motivo | Programas |
|---|---|
| Já temos um que faz o mesmo | os outros 32: relógios, calendários, baterias, volumes, tocadores, áreas de trabalho e medidores de CPU, memória, temperatura e rede |
| O sistema já faz | `wmthemech`, `wmressel`, `wmxres`, `wmbutton`, `buttonmaker`, `wmmenu`, `wmkeys`, `wmxss`, `wmArchUp` |
| Aparelho, serviço ou API que não existe mais | `wmisdn`, `wmppp.app`, `yawmppp`, `wmtv`, `wmradio`, `wmfemon`, `wmwebcam`, `wmcapshare`, `wmdonkeymon`, `wmckgmail`, `wmlongrun`, `wmspaceweather` |
| Correio só local ou com a senha em texto puro | `wmail`, `wmymail`, `wmjmail`, `wmpop3`, `wmpop3lb`, `wmbiff` |
| GTK 2 ou biblioteca que o Manjaro não tem | `washerdryer`, `wmtrash`, `wmframepic` |
| Sem licença que permita distribuir | `wmtetris`, `wmswallow`, `wmfortune`, `wmomikuzi` |
| Só animação, gastando CPU sem parar; a do `wmMatrix` basta | `wmdots`, `wmtunlo` |
| Acorda o processador 87 vezes por segundo parado | `wmhdplop` |
| Troca de processo a cada mudança de teclado e perde o lugar no Dock | `fookb` |
| Uso raro demais para manter | `wmget`, `wmgrabimage` |

## Variantes do mesmo produto

| Produto | X11 | wlmaker |
|---|---|---|
| Relógio e calendário | `wmclock` | `wmclock` ou `wlmcalclock` |
| Volume | `wmix` | `wmix` ou `wlmmixer` |
| Bandeja | `wmsystemtray` | `big-wm-tray` |
| Zonas de janela | `wmake-zones` | `wmake-zones-wl` |
| Olhos | `wmeyes` | `wlmeyes` |

`wmpager` e `cnslock` não têm variante no wlmaker: as áreas de trabalho e o teclado da sessão
Wayland não chegam a programas X11 sem o foco. A ficha explica.

## Pré-requisitos

`Requires` marca bateria (`wmbattery`, `wmapmload`, `wlmbattery`), `cpufreq` (`wmcpufreq`),
sensores (`wmgtemp`) e rede sem fio (`wmwifi`). Sem o hardware a ficha diz o que falta.

## Verificar

```sh
meson test -C build catalog
tools/check-coverage.py --iso ../iso-profiles/bigcommunity/wmaker/Packages-Desktop \
  ../packages/big-dockapps/.SRCINFO
```

O segundo comando falha se um pacote de `big-dockapps` ficar fora do catálogo ou se um pacote do
catálogo faltar na ISO sem justificativa. As sete exceções da ISO são os extras acima
(`catalog/exceptions.ini`).
