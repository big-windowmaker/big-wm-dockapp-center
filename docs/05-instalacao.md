# 05 · Instalação

A janela roda sem privilégios. Instalar e desinstalar abrem o `pamac-installer`, que mostra a
transação e pede a senha pelo polkit. Depois a Central relê o banco local do pacman e diz o que
de fato aconteceu; ela não acredita no código de saída.

## Desinstalar

A confirmação lista os ícones em uso, que saem junto. Quando outro pacote precisa daquele, a
Central explica e não abre o instalador: `wmclock`, `wmcpuload`, `wmmemload` e os demais que o
`big-wm-session` exige só podem ser retirados do Dock. Os nativos do wlmaker são parte da sessão.

## Dockapp próprio

"Mais > Adicionar dockapp local…" aceita um executável, um `.desktop` ou um pacote.

- Nada é executado ao escolher o arquivo. A ficha mostra caminho e argumentos e o cadastro vai para
  "Meus DockApps".
- Um programa importado roda na prévia isolada. Para ir ao Dock a Central pergunta uma vez se ele
  pode rodar fora dela.
- Os argumentos ficam separados; não há shell no caminho.
- "Esquecer" apaga o cadastro e mantém o arquivo.

## Verificado

| Cenário | Resultado |
|---|---|
| Desinstalar e instalar pela Central, pacote a pacote | ver `matriz-de-testes.csv` |
| Autorização recusada | passou: nada muda, mensagem clara |
| Cancelado no instalador | passou |
| Repositório ou lista ausente | passou |
| Assinatura ausente | passou: recusado |
| Disco sem espaço | passou: recusado |
| Trava do pacman deixada por outro programa | passou: o pamac resolve |
| Trava do pacman em uso | passou: o pamac espera e conclui quando a trava sai |
| Componente essencial | passou: bloqueado, com o motivo |
| Dockapp próprio com espaços e acentos no caminho | passou |
| Arquivo movido depois do cadastro | passou: a ficha avisa |
| Pacote local importado | passou |
