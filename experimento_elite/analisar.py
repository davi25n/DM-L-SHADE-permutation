#!/usr/bin/env python3
"""Analise do experimento do elite (ponteiro x copia x semdup).

Le variantes/<variante>/resultados/partes/<instancia>_<objetivo>.csv
(linha: arquivo,n_jobs,n_machines,media,melhor,chamadas) e imprime, por objetivo:
  - RPD medio de cada variante, por tamanho e no total
    RPD = 100 * (media - ref) / ref, ref = menor "melhor" entre as 3 variantes naquela instancia
  - vitorias (menor media; empates contam para todas as empatadas)
  - media de chamadas da funcao objetiva
  - teste de Friedman (3 variantes) e Wilcoxon pareado (pares de variantes), sobre a media por instancia
Grava tambem resumo_elite.csv com todas as linhas.
Uso: python3 analisar.py   (dentro de experimento_elite/). So usa a biblioteca padrao.
"""
import csv, math, os, sys
from collections import defaultdict

VARIANTES = ["ponteiro", "copia", "semdup"]
OBJETIVOS = ["Makespan", "Completion"]
BASE = os.path.dirname(os.path.abspath(__file__))


def ler():
    # dados[obj][instancia][variante] = dict(n, m, media, melhor, chamadas)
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
            dados[obj][inst][v] = dict(n=int(linha[1]), m=int(linha[2]), media=float(linha[3]),
                                       melhor=float(linha[4]), chamadas=float(linha[5]))
    return dados


def normal_p_bilateral(z):
    return math.erfc(abs(z) / math.sqrt(2))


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
    Retorna (n_util, W+ , W-, p)."""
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
    return n, wp, wm, normal_p_bilateral(z)


def friedman(linhas):
    """linhas: lista de [valor_v1, valor_v2, valor_v3]. Retorna (estatistica, p) (qui-quadrado, k-1 gl)."""
    n, k = len(linhas), len(linhas[0])
    soma = [0.0] * k
    for l in linhas:
        for j, rj in enumerate(postos(l)):
            soma[j] += rj
    q = 12 / (n * k * (k + 1)) * sum(s * s for s in soma) - 3 * n * (k + 1)
    # k = 3 -> 2 graus de liberdade: p = exp(-q/2)
    p = math.exp(-q / 2) if k == 3 else float("nan")
    return q, p, [s / n for s in soma]


def main():
    dados = ler()
    saida = []
    for obj in OBJETIVOS:
        completas = {i: d for i, d in dados[obj].items() if all(v in d for v in VARIANTES)}
        faltando = sorted(set(dados[obj]) - set(completas))
        print(f"\n===================== {obj}: {len(completas)} instancias completas =====================")
        if faltando:
            print(f"  (incompletas, ignoradas: {', '.join(faltando)})")
        if not completas:
            continue

        por_tam = defaultdict(lambda: defaultdict(list))
        vitorias = defaultdict(int)
        chamadas = defaultdict(list)
        medias = {v: [] for v in VARIANTES}
        for inst in sorted(completas):
            d = completas[inst]
            ref = min(d[v]["melhor"] for v in VARIANTES)
            tam = f'{d[VARIANTES[0]]["n"]}x{d[VARIANTES[0]]["m"]}'
            menor = min(d[v]["media"] for v in VARIANTES)
            for v in VARIANTES:
                rpd = 100 * (d[v]["media"] - ref) / ref if ref else 0.0
                por_tam[tam][v].append(rpd)
                por_tam["TOTAL"][v].append(rpd)
                chamadas[v].append(d[v]["chamadas"])
                medias[v].append(d[v]["media"])
                if d[v]["media"] == menor:
                    vitorias[v] += 1
                saida.append([obj, inst, tam, v, d[v]["media"], d[v]["melhor"], d[v]["chamadas"], f"{rpd:.4f}"])

        def chave(t):
            if t == "TOTAL":
                return (10 ** 9, 0)
            n, m = t.split("x")
            return (int(n), int(m))

        print(f'\n  RPD medio (%)  {"".join(f"{v:>12}" for v in VARIANTES)}')
        for tam in sorted(por_tam, key=chave):
            linha = "".join(f"{sum(por_tam[tam][v]) / len(por_tam[tam][v]):12.4f}" for v in VARIANTES)
            print(f"  {tam:>13}  {linha}")
        print(f'\n  vitorias       {"".join(f"{vitorias[v]:12d}" for v in VARIANTES)}')
        print(f'  chamadas/exec. {"".join(f"{sum(chamadas[v]) / len(chamadas[v]):12.0f}" for v in VARIANTES)}')

        q, p, pm = friedman([[medias[v][i] for v in VARIANTES] for i in range(len(completas))])
        print(f"\n  Friedman: Q={q:.3f}  p={p:.4f}   posto medio: "
              + ", ".join(f"{v}={r:.2f}" for v, r in zip(VARIANTES, pm)) + "  (menor = melhor)")
        for a, b in [("ponteiro", "copia"), ("copia", "semdup"), ("ponteiro", "semdup")]:
            n, wp, wm, p = wilcoxon(medias[a], medias[b])
            # W+ grande = a tem medias maiores (pior) que b
            melhor = b if wp > wm else a
            print(f"  Wilcoxon {a:>8} x {b:<8}: n={n:2d}  W+={wp:6.1f}  W-={wm:6.1f}  p={p:.4f}"
                  f"   (tendencia a favor de: {melhor})")

    with open(os.path.join(BASE, "resumo_elite.csv"), "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["objetivo", "instancia", "tamanho", "variante", "media", "melhor", "chamadas", "rpd"])
        w.writerows(saida)
    print(f"\nTabela completa em resumo_elite.csv ({len(saida)} linhas)")
    print("Leitura: p < 0,05 indica diferenca significativa entre as variantes.")


if __name__ == "__main__":
    main()
