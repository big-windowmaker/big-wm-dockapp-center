# 03 · Prévia

"Testar aqui" roda o dockapp de verdade dentro do quadro de 64 × 64, um por vez.

## Como funciona

1. A Central tem um compositor Wayland mínimo (`src/stage.c`), que só conhece ladrilhos.
2. `src/preview.c` inicia o dockapp com `bubblewrap`. Lá dentro, `preview-init` abre um Xwayland
   próprio para os dockapps X11 e faz o papel do gerenciador de janelas.
3. O desenho vai para o quadro; mouse e teclado só chegam ao dockapp pelo quadro.

É o mesmo caminho nas três sessões. Não depende de XEmbed nem captura a tela.

## Isolamento

Espaços de nomes próprios de rede, processos, usuário e IPC; ambiente vazio; `/usr` e `/sys` só
para leitura; pasta pessoal temporária do usuário fictício `demo`; barramento D-Bus próprio só
nas demonstrações que precisam dele. O dockapp não enxerga o display real, a pasta pessoal, a
rede, o PipeWire, o UDisks nem o logind.

## Modos

| Modo | Quantos | Quando |
|---|---|---|
| Ao vivo | 21 | relógios, CPU, memória, calculadora, lua, globo, olhos |
| Demonstração | 27 | depende de hardware, de um serviço ou de dado pessoal: agenda, área de transferência, música, volume, energia, discos, rede, bateria, sensores, janelas |
| Imagem | 1 | `big-wm-tray`: só existe como dono da bandeja da sessão |

A demonstração é o mesmo programa com serviços de mentira (`data/demo/`). O motivo aparece na
ficha (`PreviewNote`).

Um dockapp que não está instalado também pode ser testado: a Central pede confirmação, baixa o
pacote e as dependências que faltam, com a assinatura conferida, para uma pasta temporária e o
roda de lá. Nada é instalado.

## Limpeza

Parar, trocar de item, adicionar ou fechar a janela encerra o grupo inteiro (`--die-with-parent`)
e apaga a pasta temporária. Um dockapp que não desenha em alguns segundos é encerrado com uma
mensagem.

## Verificado

| Cenário | Resultado |
|---|---|
| X11: 39 de 39 variantes desenham no quadro; um processo durante, nenhum depois | passou |
| wlmaker com XWayland: 44 de 44 | passou |
| wlmaker sem XWayland: 9 de 9 nativas | passou |
| Calculadora: 7 + 5 = 12 no quadro | passou |
| 100 ciclos de testar e trocar | passou: 24 descritores do começo ao fim, memória sem crescer |
| Pacote ausente testado sem instalar; falha de rede com mensagem | passou |

O `wmcube` ficava 3 s em branco antes do primeiro desenho, na prévia e no Dock. A causa era do
programa e foi corrigida nele (`big-dockapps` 17).

## Limites

- O `bubblewrap` precisa dos espaços de nomes de usuário do kernel, ligados no Manjaro.
- A prévia mostra o ladrilho. Uma janela que o dockapp abra (menu, preferências) não aparece.
