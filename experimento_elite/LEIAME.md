# Experimento do elite (problema 2 do grupo 1)

Compara 3 versões do DM-L-SHADE que diferem só no `elite` (`dm-lshade.cc` e `de.h`):

| variante | elite guarda | duplicatas |
|---|---|---|
| `ponteiro` | ponteiros para `pop` (commit 8b82921) | sim |
| `copia` | cópias dos vetores (item 1) | sim |
| `semdup` | cópias (item 1 + item 2) | não: cada indivíduo entra no elite uma única vez (população inicial, filhos aceitos, padrões injetados) |

As linhas do item 2 em `fontes/semdup` estão marcadas com `[semdup]`.

Instâncias: Ta X01, X02 e X03 de cada classe de 20x5 a 200x20 (33 instâncias; Ta111-120 ficam de fora).
Objetivos: Makespan e Completion. Total: 33 x 2 x 3 = **198 tarefas**, 10 execuções cada.
Maior tarefa: ~1 h (200x20). Tempo total de CPU: ~54 h; com o cluster livre, termina em ~1-2 h.

## Como rodar no cluster

A pasta `experimento_elite/` precisa estar **dentro da pasta do projeto** no cluster
(`/home/cpaluno01/.local/DM-L-SHADE-permutation/experimento_elite`), porque usa `../src/instancias`.

Os executáveis já vêm prontos em `bin/`. Eles foram compilados com `-static` fora do cluster, porque o g++ do cluster não aceita `-std=c++14`.

Para recompilar uma variante (fora do cluster), copie `fontes/<v>` para uma pasta com links para `src/include`, `src/lib` e `src/input_data` do projeto e rode:
`make LDFLAGS="./src/lib/libpyclustering.a -lm -pthread -static"`

```bash
cd ~/.local/DM-L-SHADE-permutation/experimento_elite
bash preparar.sh          # compila as 3 variantes e gera comandos_elite.txt (198 linhas)
qsub elite.pbs            # envia o job array
qstat -t -u $USER         # acompanha
ls variantes/*/resultados/partes | grep -c csv    # quantas terminaram (esperado: 198)
python3 analisar.py       # quando terminar
```

Tarefas que falharem podem ser refeitas com `qsub -J <inicio>-<fim> elite.pbs` (veja `logs/`).

## Como ler o resultado

`analisar.py` mostra, por objetivo:

- o RPD médio de cada variante, por tamanho e no total. RPD = 100·(média − ref)/ref, em que ref é o menor "melhor" das 3 variantes na instância. Menor é melhor.
- as vitórias e as chamadas da função objetiva por execução.
- o teste de Friedman (as 3 juntas) e o de Wilcoxon (aos pares). p < 0,05 indica diferença significativa.

Também grava `resumo_elite.csv` com todas as linhas.
