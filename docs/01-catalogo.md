# 01 · Catálogo

Fonte única: `catalog/dockapps.desktop.in`. A compilação junta as traduções e gera
`/usr/share/big-wm-dockapps/dockapps.ini`, do pacote `big-wm-dockapp-catalog`, lido pela
Central, pelo menu e pelo login. Os campos estão descritos em `src/catalog.h`. As mudanças do
usuário ficam em `~/.config/big-wm/dockapps.ini` e nunca no arquivo do pacote.

## Totais

| | |
|---|---|
| Produtos (fichas) | 44 |
| Variantes (executáveis) | 49 |
| Pacotes | 41 |
| Variantes no X11 | 39 |
| Variantes no wlmaker pelo XWayland | 35 |
| Variantes nativas do wlmaker | 10 |
| Teste ao vivo, demonstração, só imagem | 21, 27, 1 |

## Reconciliação com o inventário

Os 49 candidatos do inventário existem e estão no catálogo; nenhum foi descartado. A `libdockapp`
fica de fora por ser biblioteca (`catalog/exceptions.ini`). Diferenças confirmadas:

- `wmCalClock` (X11, pacote `wmcalclock`) e `wlmcalclock` (nativo) são programas distintos.
- `mount.app` é o programa e `mountapp`, o pacote.
- `big-wm-clock`, `big-wm-mixer` e `big-wm-systemtray` são invólucros; `Program` guarda o nome
  do programa real.
- `wmnet`, `wmpulsemixer` e `wmeyes` recebem `-w`; o comando de `wmusic -c` é um argumento só.
- A classe de janela de `minicontrol`, `minidock`, `wmudmount` e `wmshutdown` começa com
  maiúscula na segunda parte. Com a classe errada o ícone era colocado e nunca reconhecido.
- `wmweather` usa a estação de `~/.wmweatherrc`, quando o arquivo existe.

## Variantes do mesmo produto

| Produto | X11 | wlmaker |
|---|---|---|
| Relógio e calendário | `wmclock` | `wmclock` ou `wlmcalclock` |
| Volume | `wmix` | `wmix` ou `wlmmixer` |
| Bandeja | `wmsystemtray` | `big-wm-tray` |
| Zonas de janela | `wmake-zones` | `wmake-zones-wl` |
| Olhos | `wmeyes` | `wlmeyes` |

`wmpager` não tem variante no wlmaker: as áreas de trabalho da sessão Wayland não chegam a
programas X11. A ficha explica e sugere as setas do Clip.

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
catálogo faltar na ISO sem justificativa. Resultado: **passou**, sem exceções na ISO.
