#!/usr/bin/env python3
"""Junta os resultados da rodada final e compara o DM-L-SHADE com os 5 BRKGAs.

Uso (dentro de rodada_final/):  python3 comparar.py

Entradas:
  resultados/partes/<instancia>_<objetivo>.csv   uma linha: nome,n_jobs,n_machines,media,melhor,chamadas
  brkga/results_brkga_<metodo>_90_<objetivo>_<taillard|vrf>.csv   brutos t90, uma linha por execucao (semente)
  limites/taillard_ub.csv, limites/vfr_ub.csv    upper bounds do makespan

Saidas em tabelas/:
  nossos_ta.csv, nossos_vfr.csv, nossos_i.csv    nossos resultados: media, melhor e chamadas de cada objetivo
  comparacao_<objetivo>_<conjunto>_por_instancia.csv
  comparacao_<objetivo>_<conjunto>_por_grupo.csv
  (objetivo: makespan, completion; conjunto: taillard, vfr)

RPD = 100 * (valor - referencia) / referencia
  referencia do makespan: upper bound (Taillard: tabela antiga; VFR: Zenodo, Brunner v14)
  referencia do completion: o melhor valor encontrado por qualquer algoritmo na instancia
  rpd_medio usa a media das 5 execucoes; rpd_menor usa a melhor
Na comparacao de Taillard o DM-L-SHADE usa so a semente 2 (TaXXX_2): makespan e completion nao dependem das due dates.
"""
import csv
import glob
import os
import re
import sys
from collections import defaultdict

OBJETIVOS = ['Makespan', 'Tardiness', 'TMAX', 'Completion']
NOSSO = 'DM-L-SHADE'
os.makedirs('tabelas', exist_ok=True)


def fmt(x, casas):
    return '' if x is None else f'{x:.{casas}f}'


# ---------------------------------------------------------------- nossos resultados
# nossos[(base, objetivo)] = (n, m, media, melhor, chamadas); base = nome do arquivo sem .txt (ex.: Ta001_2)
nossos = {}
for caminho in glob.glob('resultados/partes/*.csv'):
    stem = os.path.basename(caminho)[:-4]
    base, objetivo = stem.rsplit('_', 1)
    linha = open(caminho).read().strip()
    if objetivo not in OBJETIVOS or not linha:
        print(f'Aviso: parte ignorada: {caminho}')
        continue
    c = linha.split(',')
    nossos[(base, objetivo)] = (int(c[1]), int(c[2]), float(c[3]), float(c[4]), float(c[5]))


def conjunto(base):
    if base.startswith('VFR'):
        return 'vfr'
    if base.startswith('Ta'):
        return 'ta'
    return 'i'


def chave_ordem(base):
    return [int(t) if t.isdigit() else t for t in re.split(r'(\d+)', base)]


for conj, objs in [('ta', OBJETIVOS), ('vfr', ['Makespan', 'Completion']), ('i', OBJETIVOS)]:
    bases = sorted({b for (b, _) in nossos if conjunto(b) == conj}, key=chave_ordem)
    caminho = f'tabelas/nossos_{conj}.csv'
    with open(caminho, 'w', newline='') as f:
        w = csv.writer(f)
        w.writerow(['arquivo', 'n_jobs', 'n_machines'] + [f'{o.lower()}_{c}' for o in objs for c in ('media', 'melhor', 'chamadas')])
        faltando = 0
        for b in bases:
            n = m = None
            linha = []
            for o in objs:
                r = nossos.get((b, o))
                if r is None:
                    faltando += 1
                    linha += ['', '', '']
                else:
                    n, m = r[0], r[1]
                    linha += [fmt(r[2], 1), fmt(r[3], 1), fmt(r[4], 1)]
            w.writerow([b, n, m] + linha)
    print(f'{caminho}: {len(bases)} arquivos' + (f', {faltando} resultados faltando' if faltando else ''))

# ---------------------------------------------------------------- BRKGAs (brutos t90)
# brkga[(objetivo, conjunto)][metodo][instancia] = lista de valores das execucoes
brkga = defaultdict(lambda: defaultdict(lambda: defaultdict(list)))
padrao = re.compile(r'results_(brkga_\w+?)_90_(makespan|completion)_(taillard|vrf|vfr)\.csv$')
for caminho in sorted(glob.glob('brkga/*.csv')):
    achou = padrao.search(os.path.basename(caminho))
    if not achou:
        continue
    metodo, obj, conj = achou.groups()
    conj = 'vfr' if conj == 'vrf' else conj  # os arquivos do Drive usam "vrf"
    for r in csv.DictReader(open(caminho)):
        inst = r['instancia'].strip()
        inst = inst[:-4] if inst.endswith('.txt') else inst
        if inst.lower().startswith('ta'):
            inst = 'Ta' + inst[2:]
        brkga[(obj, conj)][metodo][inst].append(float(r[obj]))
if not brkga:
    print('Aviso: nenhum arquivo de BRKGA em brkga/ (esperado: results_brkga_<metodo>_90_<objetivo>_<taillard|vrf>.csv)')


def ler_ub(caminho):
    return {r['instancia']: (int(r['n_jobs']), int(r['n_machines']), float(r['upper_bound'])) for r in csv.DictReader(open(caminho))}


ubs = {'taillard': ler_ub('limites/taillard_ub.csv'), 'vfr': ler_ub('limites/vfr_ub.csv')}


def rpd(valor, ref):
    return None if valor is None or not ref else 100.0 * (valor - ref) / ref


resumo = []
for obj in ['makespan', 'completion']:
    for conj in ['taillard', 'vfr']:
        metodos = sorted(brkga[(obj, conj)])
        algoritmos = [NOSSO] + metodos
        linhas = []
        for inst, (n, m, ub) in sorted(ubs[conj].items(), key=lambda kv: chave_ordem(kv[0])):
            base = inst + '_2' if conj == 'taillard' else inst
            valores = {}  # algoritmo -> (media, melhor)
            r = nossos.get((base, obj.capitalize()))
            valores[NOSSO] = (r[2], r[3]) if r else (None, None)
            for met in metodos:
                execs = brkga[(obj, conj)][met].get(inst)
                valores[met] = (sum(execs) / len(execs), min(execs)) if execs else (None, None)
            if obj == 'makespan':
                ref = ub
            else:
                melhores = [v[1] for v in valores.values() if v[1] is not None]
                ref = min(melhores) if melhores else None
            linhas.append((inst, n, m, ref, valores))

        nome_ref = 'upper_bound' if obj == 'makespan' else 'melhor_conhecido'
        caminho = f'tabelas/comparacao_{obj}_{conj}_por_instancia.csv'
        with open(caminho, 'w', newline='') as f:
            w = csv.writer(f)
            w.writerow(['instancia', 'n_jobs', 'n_machines', nome_ref]
                       + [f'{a}_{c}' for a in algoritmos for c in ('media', 'melhor', 'rpd_medio', 'rpd_menor')])
            for inst, n, m, ref, valores in linhas:
                cel = []
                for a in algoritmos:
                    media, melhor = valores[a]
                    cel += [fmt(media, 2), fmt(melhor, 1), fmt(rpd(media, ref), 3), fmt(rpd(melhor, ref), 3)]
                w.writerow([inst, n, m, fmt(ref, 0)] + cel)

        # por grupo n x m: media dos RPDs das instancias do grupo
        grupos = defaultdict(lambda: defaultdict(lambda: ([], [])))
        for inst, n, m, ref, valores in linhas:
            for a in algoritmos:
                media, melhor = valores[a]
                if media is not None and ref:
                    for g in (f'{n} x {m}', 'Média geral'):
                        grupos[g][a][0].append(rpd(media, ref))
                        grupos[g][a][1].append(rpd(melhor, ref))
        caminho = f'tabelas/comparacao_{obj}_{conj}_por_grupo.csv'
        ordem = sorted((g for g in grupos if g != 'Média geral'), key=lambda g: tuple(map(int, g.split(' x '))))
        with open(caminho, 'w', newline='') as f:
            w = csv.writer(f)
            w.writerow(['grupo'] + [f'{a}_{c}' for a in algoritmos for c in ('rpd_medio', 'rpd_menor')])
            for g in ordem + ['Média geral']:
                cel = []
                for a in algoritmos:
                    medios, menores = grupos[g][a]
                    cel += [fmt(sum(medios) / len(medios), 2) if medios else '', fmt(sum(menores) / len(menores), 2) if menores else '']
                w.writerow([g] + cel)

        faltam = sum(1 for l in linhas for a in algoritmos if l[4][a][0] is None)
        geral = grupos['Média geral']
        resumo.append((obj, conj, len(linhas), faltam, algoritmos,
                       {a: (sum(geral[a][0]) / len(geral[a][0]) if geral[a][0] else None,
                            sum(geral[a][1]) / len(geral[a][1]) if geral[a][1] else None) for a in algoritmos}))

# ---------------------------------------------------------------- resumo na tela
print()
for obj, conj, n_inst, faltam, algoritmos, geral in resumo:
    print(f'== {obj} {conj}: {n_inst} instancias' + (f' ({faltam} resultados faltando)' if faltam else ''))
    print(f'   {"algoritmo":<16}{"rpd_medio":>10}{"rpd_menor":>10}')
    for a in sorted(algoritmos, key=lambda a: (geral[a][0] is None, geral[a][0] or 0)):
        print(f'   {a:<16}{fmt(geral[a][0], 2):>10}{fmt(geral[a][1], 2):>10}')
print('\nTabelas em tabelas/')
