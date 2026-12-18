# Experimento de exploração: reinício (ideia B) e população sem repetidas

Status: pronto para o cluster.

## O teste
- **Variantes:** as 4 (desenho 2×2: o efeito de cada ideia sozinha e das duas juntas).
- **Instâncias:**
  - Taillard: Ta X01 a X05 das 12 classes, de 20x5 a 500x20 (60 instâncias);
  - VFR: as de números 1 e 2 de 100x20, 100x60, 200x20, 400x20 e 800x20 (10 instâncias).
- **Objetivos:** Makespan e Completion.
- **Total:** **560 tarefas**, ~364 h de CPU. A maior tarefa (VFR800x20) leva ~4 h, então o teste inteiro leva ~5 h com ~168 vagas livres, e ~6-7 h com metade das vagas.
- **Ordem:** `comandos_exploracao.txt` já vem pronto, das tarefas mais longas para as mais curtas, com as 4 variantes de cada instância juntas (rodam ao mesmo tempo, sob a mesma carga).

```bash
cd ~/.local/DM-L-SHADE-permutation/experimento_exploracao
bash preparar.sh
qsub exploracao.pbs
ls variantes/*/resultados/partes | grep -c csv    # esperado: 560
python3 analisar.py
```

O `analisar.py` mostra, por objetivo:
- o RPD por conjunto e tamanho, as vitórias e as chamadas;
- o Friedman (4 variantes) e 5 Wilcoxon aos pares, com correção de Holm;
- tudo para todas as instâncias, só Taillard e só VFR.

O fonte é um só (`fonte/dm-lshade.cc` e `fonte/de.h`; o diff contra o `src/` está em `exploracao.patch`), com duas chaves de compilação:
- `USE_RESTART`
- `USE_UNIQUE_POP`

Com as duas desligadas, o comportamento é o do `src/`.

| executável (`bin/`) | `USE_RESTART` | `USE_UNIQUE_POP` |
|---|---|---|
| `solver_atual` | (é o próprio `src/`, com a ideia A) | |
| `solver_reinicio` | 1 | 0 |
| `solver_unico` | 0 | 1 |
| `solver_reinicio_unico` | 1 | 1 |

Os executáveis são estáticos (`-static`), porque o g++ do cluster não aceita `-std=c++14`.

## Reinício (ideia B)
- Reinicia quando passam 10% do orçamento (tempo ou avaliações) sem novidade. Novidade é uma melhora do melhor global ou um reinício.
- Não há reinícios depois de 90% do orçamento.
- Antes de reiniciar, a população é oferecida ao elite.
- No r-ésimo reinício, os r primeiros do elite voltam para a população, sem nova avaliação, com teto de 10% da população (mínimo 1).
- O resto da população é aleatório uniforme e avaliado na hora.
- Mantém o elite e as memórias de F e CR; esvazia o arquivo.
- A população fica no tamanho da redução linear.

## População sem repetidas
Só se aplica no flowshop; o modo CEC não muda.

**A regra:** nenhum indivíduo novo entra na população com uma sequência que já esteja nela.

- **Filho com a mesma sequência do pai:** é verificado com n comparações (as chaves do filho, lidas na ordem do pai, precisam ser crescentes). Ele **não é avaliado**, herda o fitness do pai e substitui o pai (as chaves se movem, a sequência fica).
- **Filho aceito pela seleção com sequência diferente:**
  - é decodificado a partir da sequência do pai, por ordenação por inserção (com recurso à `bucket_sort_decode` se a ordem mudou muito ou se há empates nas chaves);
  - se repetir outro indivíduo, é **rejeitado** e o pai fica.
- **Padrões da mineração:** os que repetem alguém da população não são injetados nem avaliados.
- **Redução da população e reinício:** mantêm as sequências alinhadas com a população.
- **Elite:** reaproveita o hash da população, sem decodificar de novo.

**Memória extra:** população × n inteiros, no pior caso ~46 MB (VFR800).

## Verificação local
Foi feita com uma cópia de depuração com as duas chaves ligadas, uma execução de cada caso.

- **Fitness herdado (filho = pai):** 0 erros em ~7 mil amostras reavaliadas.
- **Sequências guardadas:** 0 divergências em ~550 mil checagens.
- **Repetidas na população:** 0 nas instâncias Ta. Com n = 4 (I_2_4_2_1) só existem 24 sequências para uma população de 72, então há repetidas na população inicial, e nenhuma nova entra.
- **Avaliações economizadas:**
  - Completion Ta031: 23%
  - Completion Ta061: 39%
  - Makespan Ta031: 2%
