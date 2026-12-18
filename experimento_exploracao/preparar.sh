#!/bin/bash
# Prepara o experimento de exploracao: monta as pastas das 4 variantes (comandos_exploracao.txt ja vem pronto).
# Rodar no no de entrada, de dentro de experimento_exploracao/ (que fica na pasta do projeto):
#   cd experimento_exploracao && bash preparar.sh
#
# Variantes (mesmo fonte, chaves de compilacao; ver LEIAME.md):
#   atual:          o src/ (com a ideia A)
#   reinicio:       USE_RESTART=1
#   unico:          USE_UNIQUE_POP=1
#   reinicio_unico: USE_RESTART=1 USE_UNIQUE_POP=1
set -e
cd "$(dirname "$0")"
PROJ=$(cd .. && pwd)   # pasta do projeto: de onde vem src/instancias/

[ -d "$PROJ/src/instancias" ] || { echo "Erro: $PROJ/src/instancias nao existe"; exit 1; }
[ -f comandos_exploracao.txt ] || { echo "Erro: comandos_exploracao.txt nao existe"; exit 1; }

# executaveis prontos em bin/ (compilados com -static fora do cluster: o g++ do cluster nao aceita -std=c++14)
for v in atual reinicio unico reinicio_unico; do
  echo "== $v"
  [ -x "bin/solver_$v" ] || { echo "Erro: bin/solver_$v nao existe"; exit 1; }
  rm -rf "variantes/$v"
  mkdir -p "variantes/$v/src" "variantes/$v/resultados"
  cp "bin/solver_$v" "variantes/$v/solver"
  ln -s "$PROJ/src/instancias" "variantes/$v/src/instancias"
done

mkdir -p logs
echo
echo "Pronto: $(wc -l < comandos_exploracao.txt) comandos em comandos_exploracao.txt"
echo "Para enviar:  qsub exploracao.pbs"
