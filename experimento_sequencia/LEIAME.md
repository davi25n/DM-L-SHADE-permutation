# Teste do elite único por sequência (ideia A)

Muitos vetores de chaves diferentes decodificam para a mesma sequência de jobs. Hoje o elite rejeita só vetores de chaves repetidos, então pode ficar cheio de cópias disfarçadas da mesma sequência.

Medição com Completion:
- no Ta031, o elite de 90 posições tinha **1 sequência só** a partir de 26% do tempo;
- no Ta061, tinha **2 sequências** em 180 posições.

| variante | uma solução entra no elite se... |
|---|---|
| `atual` | o vetor de chaves for novo |
| `sequnica` | a **sequência decodificada** for nova (hash da sequência, com a mesma decodificação da função objetiva; ver `sequnica.patch`) |

Na variante `sequnica`, o elite ficou com 90 sequências distintas em 90 durante a execução toda.

Escopo: Ta X01 a X05 das classes de 20x5 a 200x20 (55 instâncias), com Makespan e Completion, nas 2 variantes. Total: **220 tarefas**. A maior tarefa leva cerca de 1 h, então o teste cabe em ~1h10 com o cluster livre.

```bash
cd ~/.local/DM-L-SHADE-permutation/experimento_sequencia
bash preparar.sh
qsub sequencia.pbs
ls variantes/*/resultados/partes | grep -c csv    # esperado: 220
python3 analisar.py
```
