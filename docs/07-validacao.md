# 07 · Validação

Cada linha de `matriz-de-testes.csv` é um programa de pacote numa sessão, com 15 verificações. Os 129 do código-fonte têm
outra prova: baixar, conferir, compilar e desenhar no quadro ([instalação](05-instalacao.md#do-código-fonte)). "passou" só
aparece no que foi executado.

| Sessão | passou | falhou | bloqueado | não executado | não aplicável |
|---|---|---|---|---|---|
| X11 | 541 | 0 | 15 | 76 | 208 |
| wlmaker com XWayland | 607 | 0 | 26 | 25 | 182 |
| wlmaker sem XWayland | 231 | 0 | 8 | 3 | 598 |

- **Bloqueado:** `wmbattery` e `wmix` não iniciam sem bateria e sem placa de som; pacotes que a
  sessão exige não podem ser desinstalados, por decisão do projeto.
- **Não executado:** instalar e desinstalar pela Central na outra sessão, ou pacotes que não estavam
  no repositório da máquina virtual, como os sete dockapps extras.
- **Não aplicável:** variante de outra sessão, programa sem preferências ou de instância única.

**Cópias:** duas de cada programa, lado a lado, no laboratório. 23 dos pacotes aceitam no wlmaker e no X11; o
`big-wm-clock-calendar` e o controle do Dock com abas são de instância única; `wmbattery`, `wmix`, `wmwork` e `wmtictactoe` não
puderam ser vistos aos pares.

A coluna "Evidência" diz a versão de cada linha: windowmaker -31 e wlmaker -34 na maior parte. Nas
versões -32 e -35, que a Central exige, foram repetidos os sete extras e, pela janela, adicionar,
mover, desfazer e remover em cada sessão.

## Onde foi testado

| Ambiente | Usado para |
|---|---|
| Testes do Meson: catálogo e arquivos do usuário, teclas de acesso, compositor da prévia | todo pull request |
| CI: os mesmos testes, catálogo comparado com o `big-dockapps` e com a ISO, pacote e namcap | todo pull request |
| Laboratório: Window Maker em Xvfb e wlmaker sem tela, com perfil descartável | matriz, prévias, sessões repetidas, tema escuro, escala 2× |
| Máquina virtual com a ISO, 2 processadores e 4 GiB, login pelo wdm | prova do cubo, pacotes, migração, conta nova, tempos |

Nada foi testado em computador físico.

## Prova do cubo

Na máquina virtual, nas duas sessões: procurar, testar no quadro, parar, pôr entre dois
lançadores, sair e entrar, encontrar o cubo no mesmo lugar uma vez só, remover, sair e entrar de
novo e não encontrá-lo. **Passou** no X11 e no wlmaker com XWayland; também com o nativo
`wlmcalclock`.

## Desempenho

Máquina virtual, 1280 × 800.

| Medida | X11 | wlmaker |
|---|---|---|
| Abrir, disco frio (3 vezes) | 919 a 1085 ms | 509 a 523 ms |
| Abrir de novo, mediana / p95 (10) | 237 / 297 ms | 158 / 161 ms |
| Parada na tela, sem teste | 0 CPU, nenhum despertar | 0 CPU em 10 s |
| Memória (PSS) | 13,8 MiB | 13,8 MiB |
| Busca até desenhar, mediana / p95 (32) | não medida | 6,5 / 11,3 ms |
| 50 e 100 ciclos de teste | nenhum processo ou pasta para trás | 24 descritores do começo ao fim; PSS de 25,4 a 19,8 MiB |

Fechada, a Central não deixa nada em execução.

## Antes e depois

| | Antes | Depois |
|---|---|---|
| Ver um dockapp antes de usá-lo | impossível | no quadro, sem tocar na sessão |
| Pôr no Dock ou no Clip | iniciar e arrastar | um botão, com lugar escolhido |
| Remover com o programa parado | só no menu do ícone | na ficha |
| Lista de dockapps | dentro de um script | catálogo único para Central, menu e login |

## Regressões

| Suíte | Resultado |
|---|---|
| big-wm `tests/run.sh` | passou |
| Testes do Meson, também com AddressSanitizer e UBSan | passou, 3 de 3, nenhum erro de memória |
| Os 53 programas com teste no quadro, um a um | passou, 53 de 53 |
| Os 129 do código-fonte no Window Maker, com o comando do catálogo | passou: nenhum abre janela além do ícone; os de bateria, som e troca de resolução pedem o aparelho |
| wlmaker `ctest` | passou, 30 de 30 |
| windowmaker, `makepkg` com os testes do pacote | passou |
| big-dockapps, `makepkg` | passou |
| iso-profiles, testes do perfil | passou |
| Pacote da Central construído sem `docs/` | passou |

## Acessibilidade e aparência

| Cenário | Resultado |
|---|---|
| Só com o teclado | passou |
| Orca 51.2 lê galeria, ficha e mensagens | passou |
| pt_BR, espanhol e inglês (601 mensagens) | passou |
| Tema claro e escuro, escala 1× e 2× | passou |
| 1280 × 800 e 1360 × 768 | passou |

## Não executado

- Computador físico; `wmbattery` e `wmix` com bateria e placa de som.
- Dois monitores e mudança de escala no X11 (no wlmaker passou).
- ISO gerada com as mudanças.
- `wmwebcam` com uma câmera.
