#!/bin/bash
# Prepara o teste da injecao de padroes: monta as pastas das 2 variantes e gera comandos_injecao.txt.
# Rodar no no de entrada, de dentro de experimento_injecao/ (que fica na pasta do projeto):
#   cd experimento_injecao && bash preparar.sh
#
# Variantes (so a linha do mpi em dm-lshade.cc muda, ver protege.patch):
#   atual:   mpi = min(padroes, pop_size)      -> no fim da execucao pode substituir a populacao inteira
#   protege: mpi = min(padroes, pop_size - 1)  -> o melhor individuo nunca e substituido
set -e
cd "$(dirname "$0")"
PROJ=$(cd .. && pwd)   # pasta do projeto: de onde vem src/instancias/

[ -d "$PROJ/src/instancias" ] || { echo "Erro: $PROJ/src/instancias nao existe"; exit 1; }

# executaveis prontos em bin/ (compilados com -static fora do cluster: o g++ do cluster nao aceita -std=c++14)
for v in atual protege; do
  echo "== $v"
  [ -x "bin/solver_$v" ] || { echo "Erro: bin/solver_$v nao existe"; exit 1; }
  rm -rf "variantes/$v"
  mkdir -p "variantes/$v/src" "variantes/$v/resultados"
  cp "bin/solver_$v" "variantes/$v/solver"
  ln -s "$PROJ/src/instancias" "variantes/$v/src/instancias"
done

# 5 instancias de cada classe de Taillard de 20x5 a 200x10 (Ta001-005, Ta011-015, ..., Ta091-095).
# Ta101+ (200x20) fica de fora para o teste caber em 1 h: a maior tarefa (200x10) leva ~30 min.
# As maiores primeiro; as 2 variantes de cada instancia ficam juntas (rodam ao mesmo tempo, mesma carga).
instancias=""
for classe in 9 8 7 6 5 4 3 2 1 0; do
  for k in 1 2 3 4 5; do instancias="$instancias $(printf 'Ta%03d_2.txt' $((classe * 10 + k)))"; done
done

rm -f comandos_injecao.txt
for inst in $instancias; do
  for obj in Makespan Completion; do
    for v in atual protege; do
      echo "cd variantes/$v && ./solver --partes --i $obj $inst" >> comandos_injecao.txt
    done
  done
done

mkdir -p logs
echo
echo "Pronto: $(wc -l < comandos_injecao.txt) comandos em comandos_injecao.txt"
echo "Para enviar:  qsub injecao.pbs"
