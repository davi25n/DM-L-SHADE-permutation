# Rodada final

Todas as instâncias, 5 execuções por objetivo, com o `src/` atual (população sem repetidas e reinício).

## O que roda
- **Ta:** os 720 arquivos (Ta001 a Ta120, sementes 2 a 7), com os 4 objetivos.
- **VFR:** as 240, com Makespan e Completion.
- **I:** as 420, com os 4 objetivos.

São 5040 tarefas, uma por instância e objetivo, ordenadas das mais longas para as mais curtas em `comandos.txt`. Somam cerca de 1750 h de CPU. A maior tarefa (VFR 800×60) leva 6 h.

## No cluster
```bash
cd ~/.local/DM-L-SHADE-permutation/rodada_final
mkdir -p logs && qsub final.pbs
ls resultados/partes | wc -l     # esperado: 5040
python3 comparar.py
```

O `solver` desta pasta já é estático, compilado no codespace. O link `src` aponta para `../src`, onde estão as instâncias.

## A comparação
Antes de rodar o `comparar.py`, copie para `brkga/` os brutos t90 dos BRKGAs, que estão no Drive em `resultados_ronald/brkga/<taillard|vrf>/csv_bruto/<makespan|completion>/`. São os 20 arquivos `results_brkga_<metodo>_90_<objetivo>_<taillard|vrf>.csv`.

O script gera em `tabelas/`:
- **`nossos_ta.csv`, `nossos_vfr.csv`, `nossos_i.csv`:** os nossos resultados, com média, melhor e chamadas de cada objetivo.
- **`comparacao_<objetivo>_<conjunto>_por_instancia.csv`:** para cada algoritmo, `media`, `melhor`, `rpd_medio` e `rpd_menor`.
- **`comparacao_<objetivo>_<conjunto>_por_grupo.csv`:** o RPD médio e o RPD menor por grupo n×m, mais a média geral.

Na comparação de Taillard, o DM-L-SHADE usa só a semente 2 (`TaXXX_2`), porque Makespan e Completion não dependem das due dates.

**Referência do RPD:**
- **Makespan Taillard:** os upper bounds da tabela de comparação antiga (`limites/taillard_ub.csv`).
- **Makespan VFR:** os upper bounds de Brunner, versão 14 no Zenodo, registro 25078053 (`limites/vfr_ub.csv`).
- **Completion:** a melhor solução encontrada por qualquer um dos 6 algoritmos naquela instância.
