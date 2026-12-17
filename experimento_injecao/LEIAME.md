# Teste da injeção de padrões

No fim da execução a população encolhe até 4 indivíduos, mas o número de padrões é fixo (13 no Ta031, 26 no Ta061). Quando a população fica menor ou igual ao número de padrões, a injeção substitui todos os indivíduos, inclusive o melhor.

Na medição, isso aconteceu de 3 a 7 vezes por execução, sempre no último ~1% do tempo.

| variante | linha do `mpi` em `dm-lshade.cc` |
|---|---|
| `atual` | `min(padrões, pop_size)`: pode substituir a população inteira |
| `protege` | `min(padrões, pop_size - 1)`: o melhor nunca é substituído (ver `protege.patch`) |

Escopo: Ta X01 a X05 das classes de 20x5 a 200x10 (50 instâncias), com Makespan e Completion, nas 2 variantes. Total: **200 tarefas**. A maior tarefa leva cerca de 30 min, então o teste cabe em ~1 h com o cluster livre.

Os executáveis estáticos estão prontos em `bin/`.

```bash
cd ~/.local/DM-L-SHADE-permutation/experimento_injecao
bash preparar.sh
qsub injecao.pbs
ls variantes/*/resultados/partes | grep -c csv    # esperado: 200
python3 analisar.py
```
