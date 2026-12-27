# 01 · Catálogo

Fonte única: `catalog/dockapps.desktop.in`. A compilação junta as traduções e gera
`/usr/share/big-wm-dockapps/dockapps.ini`, do pacote `big-wm-dockapp-catalog`, lido pela
Central, pelo menu e pelo login. Os campos estão descritos em `src/catalog.h`. As mudanças do
usuário ficam em `~/.config/big-wm/dockapps.ini` e nunca no arquivo do pacote.

## Totais

| | |
|---|---|
| Produtos (fichas) | 51 |
| Variantes (executáveis) | 56 |
| Pacotes | 48 |
| Variantes no X11 | 46 |
| Variantes no wlmaker pelo XWayland | 41 |
| Variantes nativas do wlmaker | 10 |
| Teste ao vivo, demonstração, só imagem | 26, 27, 3 |

## Reconciliação com o inventário

Os 49 candidatos do inventário existem e estão no catálogo; nenhum foi descartado. Os outros sete
vieram depois, do window-maker/dockapps. A `libdockapp`
fica de fora por ser biblioteca (`catalog/exceptions.ini`). Diferenças confirmadas:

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

**Ficaram de fora:**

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
catálogo faltar na ISO sem justificativa. Resultado: **passou**. As sete exceções
da ISO são os extras acima (`catalog/exceptions.ini`).
