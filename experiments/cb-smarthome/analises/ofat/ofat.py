"""Dados do OFAT: gera as entradas da simulação e organiza os resultados.

gerar_entradas(): ofat.toml -> datasets/. O scenario_index 0 é o ponto base; os demais alteram um único fator.
O fallback do CB não é um fator: fica fixo, e cada tipo tem o seu ponto base e as suas variações.
gerar_datasets(): results/results-ofat.csv -> datasets/dataset-ofat.csv (uma linha por simulação) e results/<fator>.csv
(uma linha por cenário, fallback e nível; `base` = 1 no ponto base) e results/resumo_<cenario>[_<fallback>].csv (uma linha
por fator, com a amplitude de cada métrica).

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

CAMERAS = ["CS#1", "CS#2", "CS#3"]
CENARIOS = ["sem_cb", "gateway_cb", "iss_cb"]  # com os FALLBACKS, formam os cenários 1 a 5 do PLANNER_EXPERIMENT.md
FALLBACKS = ["masking", "fail_fast"]  # tipos aceitos pelo modelo
# Arquivo de entrada -> coluna do results-ofat.csv com o scenario_index usado.
ARQUIVOS = {"cameras": "cenario_cameras", "ees": "cenario_ees", "iss": "cenario_iss", "circuit-breaker": "cenario_cb"}
# Métricas incluídas nos datasets. As demais continuam em results-ofat.csv.
METRICAS = ["tx_req_sucesso", "tx_req_falha", "tx_req_degradadas", "tr_medio_ms", "disponibilidade", "indisponibilidade"]
# Componentes na ordem dos resumos por cenário.
COMPONENTES = ["EES", "ISS", "CB", "CS", "GATEWAY"]


# --- Configuração ---

def carregar_config():
    """Devolve ({arquivo: {fator: (base, [níveis])}}, [fallbacks]), com níveis só nos fatores selecionados."""
    with open(RAIZ / "ofat.toml", "rb") as f:
        bruto = tomllib.load(f)
    escolhidos = bruto.get("fatores", [])
    if desconhecidos := set(escolhidos) - {fator for a in ARQUIVOS for fator in bruto[a]}:
        raise SystemExit(f"ofat.toml: fator desconhecido em `fatores`: {', '.join(sorted(desconhecidos))}")

    fallbacks = list(dict.fromkeys(bruto["fallbacks"]))
    if not fallbacks or set(fallbacks) - set(FALLBACKS):
        raise SystemExit(f"ofat.toml: `fallbacks` deve ter um ou mais destes tipos: {', '.join(FALLBACKS)}")

    config = {arquivo: {} for arquivo in ARQUIVOS}
    for arquivo in ARQUIVOS:
        for fator, c in bruto[arquivo].items():
            base, niveis = c["base"], c.get("niveis", [])
            for v in niveis:
                if isinstance(v, str) or (isinstance(base, int) and not isinstance(v, int)):
                    raise SystemExit(f"ofat.toml: {fator}: o nível {v!r} não é do mesmo tipo da base {base!r}")
            if fator in escolhidos and not niveis:
                raise SystemExit(f"ofat.toml: {fator} foi selecionado, mas não tem níveis")
            if escolhidos and fator not in escolhidos:
                niveis = []
            # Sem repetições e sem o valor base, que já é o cenário 0.
            config[arquivo][fator] = (base, [v for v in dict.fromkeys(niveis) if v != base])
    validar(config)
    return config, fallbacks


def validar(config):
    for fator, nivel, c in variacoes(config, "cameras"):
        if c["initial_energy"] > c["energy_capacity"]:
            raise SystemExit(f"ofat.toml: {fator} = {nivel}: initial_energy não pode passar de energy_capacity")
    intervalo = min(c["request_interval"] for _, _, c in variacoes(config, "ees"))
    for fator, nivel, c in variacoes(config, "iss"):
        if not c["camera_timeout"] < c["gateway_timeout"] < intervalo:
            raise SystemExit(f"ofat.toml: {fator} = {nivel}: exige camera_timeout < gateway_timeout < "
                             f"menor request_interval ({intervalo})")


def variacoes_do_arquivo(config, fallbacks, arquivo):
    """Variações do arquivo de entrada; as do CB se repetem para cada fallback, começando pelo ponto base dele."""
    if arquivo != "circuit-breaker":
        return variacoes(config, arquivo)
    return [(fator, nivel, {**parametros, "fallback": fallback})
            for fallback in fallbacks for fator, nivel, parametros in variacoes(config, arquivo)]


def variacoes(config, arquivo):
    """Lista de (fator, nível, parâmetros); o índice na lista é o scenario_index (ver variacoes_do_arquivo)."""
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


def componente_do_fator(arquivo, fator):
    if fator == "gateway_timeout":
        return "GATEWAY"  # fica em iss.csv, mas é o prazo da comunicação com o gateway
    return {"cameras": "CS", "ees": "EES", "iss": "ISS", "circuit-breaker": "CB"}[arquivo]


def grupos(fallbacks):
    """Cada OFAT feito: (cenário, fallback). Sem CB não há fallback."""
    return [(c, f) for c in CENARIOS for f in ([""] if c == "sem_cb" else fallbacks)]


def total_simulacoes(config, fallbacks):
    """Em cada grupo, o ponto base mais cada nível dos fatores que têm efeito no cenário."""
    return sum(1 + sum(len(niveis) for arquivo in ARQUIVOS for fator, (_, niveis) in config[arquivo].items()
                       if cenario in cenarios_do_fator(arquivo, fator))
               for cenario, _ in grupos(fallbacks))


def montar_csv(linhas):
    saida = io.StringIO()
    w = csv.DictWriter(saida, linhas[0].keys(), lineterminator="\n")
    w.writeheader()
    w.writerows(linhas)
    return saida.getvalue()


# --- Entradas da simulação ---

def montar_entrada(config, fallbacks, arquivo):
    """Conteúdo do CSV de entrada. Em cameras.csv, cada variação ocupa uma linha por câmera."""
    ids = [{"camera_id": c} for c in CAMERAS] if arquivo == "cameras" else [{}]
    return montar_csv([{"scenario_index": i, **id_, **parametros, "fator": fator, "nivel": nivel}
                       for i, (fator, nivel, parametros) in enumerate(variacoes_do_arquivo(config, fallbacks, arquivo))
                       for id_ in ids])


def gerar_entradas():
    config, fallbacks = carregar_config()
    ENTRADAS.mkdir(exist_ok=True)
    RESULTADOS.parent.mkdir(exist_ok=True)  # a simulação não cria a pasta
    for arquivo in ARQUIVOS:
        destino, novo = ENTRADAS / f"{arquivo}.csv", montar_entrada(config, fallbacks, arquivo)
        # Só grava se mudou: a data do arquivo indica se os resultados estão em dia.
        mudou = not destino.exists() or destino.read_text() != novo
        if mudou:
            destino.write_text(novo)
        n = len(variacoes(config, arquivo)) - 1
        por_fallback = f" para cada fallback ({', '.join(fallbacks)})" if arquivo == "circuit-breaker" else ""
        print(f"{destino.name}: base + {n} variações{por_fallback}{'' if mudou else ' (sem mudança)'}")
    print(f"Simulações: {total_simulacoes(config, fallbacks)}")


# --- Resultados ---

def carregar_resultados(config, fallbacks):
    """Lê o results-ofat.csv, ordenado por cenário; falha se não corresponder ao ofat.toml."""
    for arquivo in ARQUIVOS:
        entrada = ENTRADAS / f"{arquivo}.csv"
        if not entrada.exists() or entrada.read_text() != montar_entrada(config, fallbacks, arquivo):
            raise SystemExit("As entradas não correspondem ao ofat.toml. Rode executar_ofat.py.")
        if not RESULTADOS.exists() or RESULTADOS.stat().st_mtime < entrada.stat().st_mtime:
            raise SystemExit("results-ofat.csv não existe ou é anterior às entradas. Rode executar_ofat.py.")
    with open(RESULTADOS, newline="") as f:
        resultados = list(csv.DictReader(f))
    esperado = total_simulacoes(config, fallbacks)
    if len(resultados) != esperado:
        raise SystemExit(f"results-ofat.csv tem {len(resultados)} simulações, mas eram esperadas {esperado}. "
                         "Rode executar_ofat.py.")
    return sorted(resultados, key=lambda r: grupos(fallbacks).index((r["cenario"], r["fallback"])))


def gerar_resumos(config, fallbacks, linhas_por_fator):
    """Grava um resumo por cenário e fallback: uma linha por fator, com a amplitude (max - min) de cada métrica."""
    for antigo in DATASETS_POR_FATOR.glob("resumo_*.csv"):  # não deixa resumos de outra configuração
        antigo.unlink()
    for cenario, fallback in grupos(fallbacks):
        resumo = []
        for arquivo in ARQUIVOS:
            for fator in config[arquivo]:
                niveis = [s for s in linhas_por_fator.get(fator, [])
                          if (s["cenario"], s["fallback"]) == (cenario, fallback)]
                if not niveis:  # fator fixo ou sem efeito neste cenário
                    continue
                linha = {"componente": componente_do_fator(arquivo, fator), "fator": fator}
                for m in METRICAS:
                    valores = [float(s[m]) for s in niveis]
                    linha[f"{m} (amplitude)"] = round(max(valores) - min(valores), 3)
                resumo.append(linha)
        if not resumo:  # nenhum fator selecionado tem efeito neste cenário
            continue
        nome = "_".join(filter(None, [cenario, fallback]))
        destino = DATASETS_POR_FATOR / f"resumo_{nome}.csv"
        destino.write_text(montar_csv(sorted(resumo, key=lambda l: COMPONENTES.index(l["componente"]))))
        print(f"Resumo de {nome} em {destino}")


def gerar_datasets():
    config, fallbacks = carregar_config()
    por_arquivo = {arquivo: variacoes_do_arquivo(config, fallbacks, arquivo) for arquivo in ARQUIVOS}

    simulacoes = []  # (fator alterado ou "base", linha do dataset)
    for r in carregar_resultados(config, fallbacks):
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

    linhas_por_fator = {}
    for arquivo in ARQUIVOS:
        for fator, (_, niveis) in config[arquivo].items():
            destino = DATASETS_POR_FATOR / f"{fator}.csv"
            if not niveis:  # fator fixo ou fora da seleção: remove o dataset antigo, se houver
                destino.unlink(missing_ok=True)
                continue
            linhas = [{"cenario": s["cenario"], "fallback": s["fallback"], fator: s[fator], "base": int(alterado == "base")}
                      | {m: s[m] for m in METRICAS}
                      for alterado, s in simulacoes
                      if alterado in ("base", fator) and s["cenario"] in cenarios_do_fator(arquivo, fator)]
            linhas.sort(key=lambda s: (grupos(fallbacks).index((s["cenario"], s["fallback"])), s[fator]))
            destino.write_text(montar_csv(linhas))
            linhas_por_fator[fator] = linhas
    print(f"{len(linhas_por_fator)} datasets por fator em {DATASETS_POR_FATOR}")

    gerar_resumos(config, fallbacks, linhas_por_fator)


if __name__ == "__main__":
    gerar_datasets()
