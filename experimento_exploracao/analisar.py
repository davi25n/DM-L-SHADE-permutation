#!/usr/bin/env python3
"""Analise do experimento de exploracao (atual x reinicio x unico x reinicio_unico).

Le variantes/<variante>/resultados/partes/<instancia>_<objetivo>.csv
(linha: arquivo,n_jobs,n_machines,media,melhor,chamadas) e imprime, por objetivo:
  - RPD medio de cada variante por conjunto e tamanho (Ta 20x5, ..., VFR 800x20), por conjunto e no total
    RPD = 100 * (media - ref) / ref, ref = menor "melhor" entre as 4 variantes naquela instancia
  - vitorias (menor media; empates contam para todas as empatadas) e chamadas da funcao objetiva por execucao
  - teste de Friedman (4 variantes) e Wilcoxon pareado entre pares de variantes, com correcao de Holm
Grava tambem resumo_exploracao.csv com todas as linhas.
Uso: python3 analisar.py   (dentro de experimento_exploracao/). So usa a biblioteca padrao.
"""
import csv, math, os, sys
from collections import defaultdict

VARIANTES = ["atual", "reinicio", "unico", "reinicio_unico"]
OBJETIVOS = ["Makespan", "Completion"]
PARES = [("atual", "reinicio"), ("atual", "unico"), ("atual", "reinicio_unico"),
         ("reinicio", "reinicio_unico"), ("unico", "reinicio_unico")]
BASE = os.path.dirname(os.path.abspath(__file__))


def ler():
    # dados[obj][instancia][variante] = dict(conj, n, m, media, melhor, chamadas)
    dados = defaultdict(lambda: defaultdict(dict))
    for v in VARIANTES:
        pasta = os.path.join(BASE, "variantes", v, "resultados", "partes")
        if not os.path.isdir(pasta):
            continue
        for nome in sorted(os.listdir(pasta)):
            if not nome.endswith(".csv"):
                continue
            inst, obj = nome[:-4].rsplit("_", 1)
            with open(os.path.join(pasta, nome)) as f:
                linha = f.readline().strip().split(",")
            if len(linha) < 6 or not linha[3]:
                print(f"aviso: {v}/{nome} vazio ou incompleto", file=sys.stderr)
                continue
            dados[obj][inst][v] = dict(conj="VFR" if inst.startswith("VFR") else "Ta",
                                       n=int(linha[1]), m=int(linha[2]), media=float(linha[3]),
                                       melhor=float(linha[4]), chamadas=float(linha[5]))
    return dados


def postos(valores):
    """postos medios (empates recebem a media dos postos)."""
    ordem = sorted(range(len(valores)), key=lambda i: valores[i])
    r = [0.0] * len(valores)
    i = 0
    while i < len(ordem):
        j = i
        while j + 1 < len(ordem) and valores[ordem[j + 1]] == valores[ordem[i]]:
            j += 1
        for k in range(i, j + 1):
            r[ordem[k]] = (i + j) / 2 + 1
        i = j + 1
    return r


def wilcoxon(a, b):
    """Wilcoxon pareado bilateral (aprox. normal, correcao de empates; diferencas zero descartadas).
    Retorna (n_util, W+, W-, p). W+ grande = a tem medias maiores (pior) que b."""
    d = [x - y for x, y in zip(a, b) if x != y]
    n = len(d)
    if n == 0:
        return 0, 0.0, 0.0, 1.0
    r = postos([abs(x) for x in d])
    wp = sum(ri for ri, di in zip(r, d) if di > 0)
    wm = sum(ri for ri, di in zip(r, d) if di < 0)
    media = n * (n + 1) / 4
    var = n * (n + 1) * (2 * n + 1) / 24
    cont = defaultdict(int)
    for x in d:
        cont[abs(x)] += 1
    var -= sum(t ** 3 - t for t in cont.values()) / 48
    if var <= 0:
        return n, wp, wm, 1.0
    z = (min(wp, wm) - media) / math.sqrt(var)
    return n, wp, wm, math.erfc(abs(z) / math.sqrt(2))


def qui2_sf(x, gl):
    """P(X > x) para qui-quadrado com gl graus de liberdade inteiros."""
    if x <= 0:
        return 1.0
    h = x / 2
    if gl % 2 == 0:
        return math.exp(-h) * sum(h ** i / math.factorial(i) for i in range(gl // 2))
    soma = sum(h ** (i - 0.5) / math.gamma(i + 0.5) for i in range(1, (gl - 1) // 2 + 1))
    return math.erfc(math.sqrt(h)) + math.exp(-h) * soma


def friedman(linhas):
    """linhas: lista de [valor por variante]. Retorna (Q, p, posto medio de cada variante)."""
    n, k = len(linhas), len(linhas[0])
    soma = [0.0] * k
    for l in linhas:
        for j, rj in enumerate(postos(l)):
            soma[j] += rj
    q = 12 / (n * k * (k + 1)) * sum(s * s for s in soma) - 3 * n * (k + 1)
    return q, qui2_sf(q, k - 1), [s / n for s in soma]


def holm(ps):
    """p-valores ajustados por Holm (mesma ordem da entrada)."""
    ordem = sorted(range(len(ps)), key=lambda i: ps[i])
    aj = [0.0] * len(ps)
    acum = 0.0
    for pos, i in enumerate(ordem):
        acum = max(acum, min(1.0, (len(ps) - pos) * ps[i]))
        aj[i] = acum
    return aj


def bloco(titulo, insts, d_obj, saida, obj):
    """imprime as tabelas e testes de um grupo de instancias (todas completas)."""
    if not insts:
        return
    print(f"\n  ----- {titulo}: {len(insts)} instancias -----")
    por_tam = defaultdict(lambda: defaultdict(list))
    vitorias = defaultdict(int)
    chamadas = defaultdict(list)
    medias = {v: [] for v in VARIANTES}
    for inst in insts:
        d = d_obj[inst]
        ref = min(d[v]["melhor"] for v in VARIANTES)
        x = d[VARIANTES[0]]
        tam = f'{x["conj"]} {x["n"]}x{x["m"]}'
        menor = min(d[v]["media"] for v in VARIANTES)
        for v in VARIANTES:
            rpd = 100 * (d[v]["media"] - ref) / ref if ref else 0.0
            por_tam[tam][v].append(rpd)
            por_tam["TOTAL"][v].append(rpd)
            chamadas[v].append(d[v]["chamadas"])
            medias[v].append(d[v]["media"])
            if d[v]["media"] == menor:
                vitorias[v] += 1
            if saida is not None:
                saida.append([obj, inst, tam, v, d[v]["media"], d[v]["melhor"], d[v]["chamadas"], f"{rpd:.4f}"])

    def chave(t):
        if t == "TOTAL":
            return ("ZZZ", 0, 0)
        c, nm = t.split(" ")
        n, m = nm.split("x")
        return (c, int(n), int(m))

    print(f'  RPD medio (%)  {"".join(f"{v:>16}" for v in VARIANTES)}')
    for tam in sorted(por_tam, key=chave):
        linha = "".join(f"{sum(por_tam[tam][v]) / len(por_tam[tam][v]):16.4f}" for v in VARIANTES)
        print(f"  {tam:>13}  {linha}")
    print(f'  vitorias       {"".join(f"{vitorias[v]:16d}" for v in VARIANTES)}')
    print(f'  chamadas/exec. {"".join(f"{sum(chamadas[v]) / len(chamadas[v]):16.0f}" for v in VARIANTES)}')

    if len(insts) < 3:
        return
    q, p, pm = friedman([[medias[v][i] for v in VARIANTES] for i in range(len(insts))])
    print(f"  Friedman: Q={q:.3f}  p={p:.4f}   posto medio: "
          + ", ".join(f"{v}={r:.2f}" for v, r in zip(VARIANTES, pm)) + "  (menor = melhor)")
    res = [wilcoxon(medias[a], medias[b]) for a, b in PARES]
    aj = holm([r[3] for r in res])
    for (a, b), (n, wp, wm, p), pa in zip(PARES, res, aj):
        melhor = b if wp > wm else a
        print(f"  Wilcoxon {a:>14} x {b:<14}: n={n:2d}  W+={wp:7.1f}  W-={wm:7.1f}  p={p:.4f}  p_holm={pa:.4f}"
              f"   (a favor de: {melhor})")


def main():
    dados = ler()
    saida = []
    for obj in OBJETIVOS:
        completas = sorted(i for i, d in dados[obj].items() if all(v in d for v in VARIANTES))
        faltando = sorted(set(dados[obj]) - set(completas))
        print(f"\n===================== {obj}: {len(completas)} instancias completas =====================")
        if faltando:
            print(f"  (incompletas, ignoradas: {', '.join(faltando)})")
        ta = [i for i in completas if not i.startswith("VFR")]
        vfr = [i for i in completas if i.startswith("VFR")]
        bloco("TODAS", completas, dados[obj], saida, obj)
        bloco("so Taillard", ta, dados[obj], None, obj)
        bloco("so VFR", vfr, dados[obj], None, obj)

    with open(os.path.join(BASE, "resumo_exploracao.csv"), "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["objetivo", "instancia", "tamanho", "variante", "media", "melhor", "chamadas", "rpd"])
        w.writerows(saida)
    print(f"\nTabela completa em resumo_exploracao.csv ({len(saida)} linhas)")
    print("Leitura: p_holm < 0,05 indica diferenca significativa (ja corrigida para as 5 comparacoes).")


if __name__ == "__main__":
    main()
