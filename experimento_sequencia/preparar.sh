#!/bin/bash
# Prepara o teste do elite unico por sequencia (ideia A): monta as pastas das 2 variantes e gera comandos_sequencia.txt.
# Rodar no no de entrada, de dentro de experimento_sequencia/ (que fica na pasta do projeto):
#   cd experimento_sequencia && bash preparar.sh
#
# Variantes (so updateElite em dm-lshade.cc e de.h mudam, ver sequnica.patch):
#   atual:    uma solucao entra no elite se o VETOR DE CHAVES for novo (varias chaves = mesma sequencia)
#   sequnica: uma solucao entra no elite so se a SEQUENCIA decodificada for nova
set -e
cd "$(dirname "$0")"
PROJ=$(cd .. && pwd)   # pasta do projeto: de onde vem src/instancias/

[ -d "$PROJ/src/instancias" ] || { echo "Erro: $PROJ/src/instancias nao existe"; exit 1; }

# executaveis prontos em bin/ (compilados com -static fora do cluster: o g++ do cluster nao aceita -std=c++14)
for v in atual sequnica; do
  echo "== $v"
  [ -x "bin/solver_$v" ] || { echo "Erro: bin/solver_$v nao existe"; exit 1; }
  rm -rf "variantes/$v"
  mkdir -p "variantes/$v/src" "variantes/$v/resultados"
  cp "bin/solver_$v" "variantes/$v/solver"
  ln -s "$PROJ/src/instancias" "variantes/$v/src/instancias"
done

# 5 instancias de cada classe de Taillard de 20x5 a 200x20 (Ta001-005, Ta011-015, ..., Ta101-105).
# A maior tarefa (200x20) leva ~1 h; com o cluster livre o teste inteiro leva ~1h10.
# As maiores primeiro; as 2 variantes de cada instancia ficam juntas (rodam ao mesmo tempo, mesma carga).
instancias=""
for classe in 10 9 8 7 6 5 4 3 2 1 0; do
  for k in 1 2 3 4 5; do instancias="$instancias $(printf 'Ta%03d_2.txt' $((classe * 10 + k)))"; done
done

rm -f comandos_sequencia.txt
for inst in $instancias; do
  for obj in Makespan Completion; do
    for v in atual sequnica; do
      echo "cd variantes/$v && ./solver --partes --i $obj $inst" >> comandos_sequencia.txt
    done
  done
done

mkdir -p logs
echo
echo "Pronto: $(wc -l < comandos_sequencia.txt) comandos em comandos_sequencia.txt"
echo "Para enviar:  qsub sequencia.pbs"
