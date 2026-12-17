#!/bin/bash
# Prepara o experimento do elite: compila as 3 variantes e gera comandos_elite.txt.
# Rodar no no de entrada, de dentro de experimento_elite/ (que fica na pasta do projeto):
#   cd experimento_elite && bash preparar.sh
#
# Variantes (so dm-lshade.cc e de.h mudam):
#   ponteiro: commit 8b82921 (elite guarda ponteiros para pop)
#   copia:    item 1 (elite guarda copias; duplicatas continuam)
#   semdup:   item 1 + item 2 (copias, e cada individuo entra no elite uma unica vez)
set -e
cd "$(dirname "$0")"
PROJ=$(cd .. && pwd)   # pasta do projeto: de onde vem include/, lib/, input_data/ e instancias/

for d in include lib input_data instancias; do
  [ -e "$PROJ/src/$d" ] || { echo "Erro: $PROJ/src/$d nao existe"; exit 1; }
done

for v in ponteiro copia semdup; do
  echo "== $v"
  rm -rf "variantes/$v"
  mkdir -p "variantes/$v/resultados"
  cp -r "fontes/$v/." "variantes/$v/"
  # o que nao muda entre variantes vem do projeto por link (nao copia 60 MB 3 vezes)
  for d in include lib input_data instancias; do ln -s "$PROJ/src/$d" "variantes/$v/src/$d"; done
  (cd "variantes/$v" && make -j4 > make.log 2>&1) || { echo "Erro ao compilar $v (veja variantes/$v/make.log)"; exit 1; }
done

# 3 instancias de cada classe de Taillard ate 200x20 (Ta111-120, 500x20, fica de fora: 2,5 h por tarefa)
# As maiores primeiro, para nao ficarem por ultimo na fila; as 3 variantes de cada instancia ficam juntas
# para rodarem ao mesmo tempo, sob a mesma carga do no.
instancias=""
for classe in 10 9 8 7 6 5 4 3 2 1 0; do
  for k in 1 2 3; do instancias="$instancias $(printf 'Ta%03d_2.txt' $((classe * 10 + k)))"; done
done

rm -f comandos_elite.txt
for inst in $instancias; do
  for obj in Makespan Completion; do
    for v in ponteiro copia semdup; do
      echo "cd variantes/$v && ./solver --partes --i $obj $inst" >> comandos_elite.txt
    done
  done
done

mkdir -p logs
echo
echo "Pronto: $(wc -l < comandos_elite.txt) comandos em comandos_elite.txt"
echo "Para enviar:  qsub elite.pbs"
