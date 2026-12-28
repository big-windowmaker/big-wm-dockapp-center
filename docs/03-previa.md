# 03 · Prévia

"Testar aqui" roda o dockapp de verdade dentro do quadro de 64 × 64, um por vez.

## Como funciona

1. A Central tem um compositor Wayland mínimo (`src/stage.c`), de 192 × 192: o
   ladrilho no meio e espaço em volta para um menu ou uma janela pequena do dockapp.
2. `src/preview.c` inicia o dockapp com `bubblewrap`. Lá dentro, `preview-init` abre um Xwayland
   próprio para os dockapps X11 e faz o papel do gerenciador de janelas.
3. O desenho vai para o quadro; o mouse só chega ao dockapp pelo quadro. O teclado
   não chega.

É o mesmo caminho nas três sessões. Não depende de XEmbed nem captura a tela.

## Isolamento

Espaços de nomes próprios de rede, processos, usuário e IPC; ambiente vazio; `/usr` e `/sys` só
para leitura; pasta pessoal do usuário fictício `demo`, na memória; barramento D-Bus próprio só
nas demonstrações que precisam dele. O dockapp não enxerga o display real, a pasta pessoal, a
rede, o PipeWire, o UDisks nem o logind.

## Modos

| Modo | Quantos | Quando |
|---|---|---|
| Ao vivo | 26 | relógios, CPU, memória, calculadora, lua, globo, olhos, jogo |
| Demonstração | 27 | depende de hardware, de um serviço ou de dado pessoal: agenda, área de transferência, música, volume, energia, discos, rede, bateria, sensores, janelas |
| Imagem | 3 | `big-wm-tray`, dono da bandeja da sessão; `wmifinfo`, sem rede para mostrar; `cnslock`, sem teclado |

A demonstração é o mesmo programa com serviços de mentira (`data/demo/`). O motivo aparece na
ficha (`PreviewNote`).

Um dockapp que não está instalado também pode ser testado: a Central mostra o pacote
e o tamanho e pede confirmação, baixa também as dependências que faltam, com a assinatura conferida,
para uma pasta temporária, e o roda de lá. Nada é instalado.

Os dockapps do código-fonte precisam ser instalados antes do teste: compilar de novo a cada vez não faria sentido.

O ladrilho nativo do wlmaker é centralizado pelo tamanho que desenha. Um dockapp X11 com transparência aparece sem fundo preto
porque a prévia não tem compositor: o `big-wm-clock-calendar` recorta a própria janela nesse caso (0.3.1).

## Limpeza

Parar, trocar de item, adicionar ou fechar a janela encerra o grupo inteiro (`--die-with-parent`)
e apaga a pasta temporária. Um dockapp que não desenha em alguns segundos é encerrado com uma
mensagem.

## Verificado

| Cenário | Resultado |
|---|---|
| Os 53 programas com teste desenham no quadro; um processo durante, nenhum depois | passou |
| wlmaker sem XWayland: 9 de 9 nativas | passou |
| Calculadora: 7 + 5 = 12 no quadro | passou |
| 100 ciclos de testar e trocar | passou: 24 descritores do começo ao fim, memória sem crescer |
| Pacote ausente testado sem instalar; falha de rede com mensagem | passou |

O `wmcube` ficava 3 s em branco antes do primeiro desenho, na prévia e no Dock. A causa era do
programa e foi corrigida nele (`big-dockapps` 17).

## Limites

- O teste inteiro tem até 256 processos e linhas de execução, 1 GiB de dados por processo e 16 conexões
  com o quadro. Se faltar memória, o kernel encerra o teste antes dos programas da sessão.
- O `bubblewrap` precisa dos espaços de nomes de usuário do kernel, ligados no Manjaro.
- Uma janela do dockapp maior que 192 × 192 aparece cortada.
- O que pede teclado não pode ser testado no quadro.
