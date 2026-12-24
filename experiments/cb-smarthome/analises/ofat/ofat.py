"""Dados do OFAT: gera as entradas da simulação e organiza os resultados.

gerar_entradas(): ofat.toml -> datasets/. O scenario_index 0 é o ponto base; os demais alteram um único fator.
gerar_datasets(): results/results-ofat.csv -> datasets/dataset-ofat.csv (uma linha por simulação) e results/<fator>.csv
(uma linha por cenário e nível; `base` = 1 no ponto base) e results/influencia.csv (efeito de cada fator em cada métrica).

Rodar este arquivo só refaz os datasets, sem simular. Para o OFAT completo, use executar_ofat.py.
"""
import csv
import io
import tomllib
from pathlib import Path

RAIZ = Path(__file__).resolve().parent
ENTRADAS = RAIZ / "datasets"
DATASET = ENTRADAS / "dataset-ofat.csv"
DATASETS_POR_FATOR = RAIZ / "results"
RESULTADOS = DATASETS_POR_FATOR / "results-ofat.csv"  # gravado por main-ofat.cc
INFLUENCIA = DATASETS_POR_FATOR / "influencia.csv"

CAMERAS = ["CS#1", "CS#2", "CS#3"]
CENARIOS = ["sem_cb", "iss_cb", "gateway_cb"]
# Arquivo de entrada -> coluna do results-ofat.csv com o scenario_index usado.
ARQUIVOS = {"cameras": "cenario_cameras", "ees": "cenario_ees", "iss": "cenario_iss", "circuit-breaker": "cenario_cb"}
# Métricas incluídas nos datasets. As demais continuam em results-ofat.csv.
METRICAS = ["req_sucesso", "req_degradadas", "req_falha", "tr_medio_ms", "tempo_disponibilidade_ms",
            "tempo_indisponibilidade_ms", "disponibilidade", "indisponibilidade"]


# --- Configuração ---

def carregar_config():
    """Devolve {arquivo: {fator: (base, [níveis])}}, com níveis só nos fatores selecionados."""
    with open(RAIZ / "ofat.toml", "rb") as f:
        bruto = tomllib.load(f)
    escolhidos = bruto.get("fatores", [])
    if desconhecidos := set(escolhidos) - {fator for a in ARQUIVOS for fator in bruto[a]}:
        raise SystemExit(f"ofat.toml: fator desconhecido em `fatores`: {', '.join(sorted(desconhecidos))}")

    config = {arquivo: {} for arquivo in ARQUIVOS}
    for arquivo in ARQUIVOS:
        for fator, c in bruto[arquivo].items():
            base, niveis = c["base"], c.get("niveis", [])
            for v in niveis:
                if isinstance(base, str) != isinstance(v, str) or (isinstance(base, int) and not isinstance(v, int)):
                    raise SystemExit(f"ofat.toml: {fator}: o nível {v!r} não é do mesmo tipo da base {base!r}")
            if fator in escolhidos and not niveis:
                raise SystemExit(f"ofat.toml: {fator} foi selecionado, mas não tem níveis")
            if escolhidos and fator not in escolhidos:
                niveis = []
            # Sem repetições e sem o valor base, que já é o cenário 0.
            config[arquivo][fator] = (base, [v for v in dict.fromkeys(niveis) if v != base])
    validar(config)
    return config


def validar(config):
    for fator, nivel, c in variacoes(config, "cameras"):
        if c["initial_energy"] > c["energy_capacity"]:
            raise SystemExit(f"ofat.toml: {fator} = {nivel}: initial_energy não pode passar de energy_capacity")
    intervalo = min(c["request_interval"] for _, _, c in variacoes(config, "ees"))
    for fator, nivel, c in variacoes(config, "iss"):
        if not c["camera_timeout"] < c["gateway_timeout"] < intervalo:
            raise SystemExit(f"ofat.toml: {fator} = {nivel}: exige camera_timeout < gateway_timeout < "
                             f"menor request_interval ({intervalo})")


def variacoes(config, arquivo):
    """Lista de (fator, nível, parâmetros); o índice na lista é o scenario_index."""
    base = {fator: b for fator, (b, _) in config[arquivo].items()}
    return [("base", "", base)] + [(fator, nivel, {**base, fator: nivel})
                                   for fator, (_, niveis) in config[arquivo].items() for nivel in niveis]


def cenarios_do_fator(arquivo, fator):
    """Cenários em que o fator tem efeito no modelo."""
    if fator == "gateway_timeout":
        return ["gateway_cb"]  # prazo do ISS para o gateway, que só existe neste cenário
    if arquivo == "circuit-breaker":
        return ["iss_cb", "gateway_cb"]
    return CENARIOS


def total_simulacoes(config):
    """Um ponto base por cenário, mais cada nível nos cenários em que o fator tem efeito."""
    return len(CENARIOS) + sum(len(niveis) * len(cenarios_do_fator(arquivo, fator))
                               for arquivo in ARQUIVOS for fator, (_, niveis) in config[arquivo].items())


def montar_csv(linhas):
    saida = io.StringIO()
    w = csv.DictWriter(saida, linhas[0].keys(), lineterminator="\n")
    w.writeheader()
    w.writerows(linhas)
    return saida.getvalue()


# --- Entradas da simulação ---

def montar_entrada(config, arquivo):
    """Conteúdo do CSV de entrada. Em cameras.csv, cada variação ocupa uma linha por câmera."""
    ids = [{"camera_id": c} for c in CAMERAS] if arquivo == "cameras" else [{}]
    return montar_csv([{"scenario_index": i, **id_, **parametros, "fator": fator, "nivel": nivel}
                       for i, (fator, nivel, parametros) in enumerate(variacoes(config, arquivo)) for id_ in ids])


def gerar_entradas():
    config = carregar_config()
    ENTRADAS.mkdir(exist_ok=True)
    RESULTADOS.parent.mkdir(exist_ok=True)  # a simulação não cria a pasta
    for arquivo in ARQUIVOS:
        destino, novo = ENTRADAS / f"{arquivo}.csv", montar_entrada(config, arquivo)
        # Só grava se mudou: a data do arquivo indica se os resultados estão em dia.
        mudou = not destino.exists() or destino.read_text() != novo
        if mudou:
            destino.write_text(novo)
        n = len(variacoes(config, arquivo)) - 1
        print(f"{destino.name}: base + {n} variações{'' if mudou else ' (sem mudança)'}")
    print(f"Simulações: {total_simulacoes(config)}")


# --- Resultados ---

def carregar_resultados(config):
    """Lê o results-ofat.csv, ordenado por cenário; falha se não corresponder ao ofat.toml."""
    for arquivo in ARQUIVOS:
        entrada = ENTRADAS / f"{arquivo}.csv"
        if not entrada.exists() or entrada.read_text() != montar_entrada(config, arquivo):
            raise SystemExit("As entradas não correspondem ao ofat.toml. Rode executar_ofat.py.")
        if not RESULTADOS.exists() or RESULTADOS.stat().st_mtime < entrada.stat().st_mtime:
            raise SystemExit("results-ofat.csv não existe ou é anterior às entradas. Rode executar_ofat.py.")
    with open(RESULTADOS, newline="") as f:
        resultados = list(csv.DictReader(f))
    esperado = total_simulacoes(config)
    if len(resultados) != esperado:
        raise SystemExit(f"results-ofat.csv tem {len(resultados)} simulações, mas eram esperadas {esperado}. "
                         "Rode executar_ofat.py.")
    return sorted(resultados, key=lambda r: CENARIOS.index(r["cenario"]))


def medir_influencia(fator, linhas):
    """Efeito do fator em cada métrica, por cenário: extremos entre os níveis testados e amplitude (max - min)."""
    influencia = []
    for cenario in CENARIOS:
        niveis = [s for s in linhas if s["cenario"] == cenario]
        if not niveis:  # o fator não tem efeito neste cenário
            continue
        base = next(s for s in niveis if s["base"])
        for m in METRICAS:
            menor, maior = min(niveis, key=lambda s: float(s[m])), max(niveis, key=lambda s: float(s[m]))
            valor_base, amplitude = float(base[m]), float(maior[m]) - float(menor[m])
            influencia.append({
                "cenario": cenario, "metrica": m, "fator": fator, "valor_base": base[m],
                "minimo": menor[m], "nivel_minimo": menor[fator], "maximo": maior[m], "nivel_maximo": maior[fator],
                "amplitude": round(amplitude, 3),
                # Vazia se a métrica é 0 no ponto base (ex.: req_degradadas sem CB).
                "amplitude_pct_base": round(100 * amplitude / valor_base, 1) if valor_base else "",
            })
    return influencia


def gerar_datasets():
    config = carregar_config()
    por_arquivo = {arquivo: variacoes(config, arquivo) for arquivo in ARQUIVOS}

    simulacoes = []  # (fator alterado ou "base", linha do dataset)
    for r in carregar_resultados(config):
        alterado, linha = "base", {"cenario": r["cenario"]}
        for arquivo, coluna in ARQUIVOS.items():
            fator, _, parametros = por_arquivo[arquivo][int(r[coluna] or 0)]
            if fator != "base":
                alterado = fator
            # Fatores que não se aplicam ao cenário ficam vazios.
            linha |= {f: v if r["cenario"] in cenarios_do_fator(arquivo, f) else "" for f, v in parametros.items()}
        simulacoes.append((alterado, linha | {m: r[m] for m in METRICAS}))
    DATASET.write_text(montar_csv([linha for _, linha in simulacoes]))
    print(f"{len(simulacoes)} simulações em {DATASET}")

    gerados, influencia = 0, []
    for arquivo in ARQUIVOS:
        for fator, (base, niveis) in config[arquivo].items():
            destino = DATASETS_POR_FATOR / f"{fator}.csv"
            if not niveis:  # fator fixo ou fora da seleção: remove o dataset antigo, se houver
                destino.unlink(missing_ok=True)
                continue
            linhas = [{"cenario": s["cenario"], fator: s[fator], "base": int(alterado == "base")}
                      | {m: s[m] for m in METRICAS}
                      for alterado, s in simulacoes
                      if alterado in ("base", fator) and s["cenario"] in cenarios_do_fator(arquivo, fator)]
            if not isinstance(base, str):
                linhas.sort(key=lambda s: (CENARIOS.index(s["cenario"]), s[fator]))
            destino.write_text(montar_csv(linhas))
            influencia += medir_influencia(fator, linhas)
            gerados += 1
    print(f"{gerados} datasets por fator em {DATASETS_POR_FATOR}")

    if influencia:
        # Em cada cenário e métrica, do fator mais influente para o menos influente.
        influencia.sort(key=lambda i: (CENARIOS.index(i["cenario"]), METRICAS.index(i["metrica"]), -i["amplitude"]))
        INFLUENCIA.write_text(montar_csv(influencia))
        print(f"Influência dos fatores em {INFLUENCIA}")
    else:
        INFLUENCIA.unlink(missing_ok=True)


if __name__ == "__main__":
    gerar_datasets()
