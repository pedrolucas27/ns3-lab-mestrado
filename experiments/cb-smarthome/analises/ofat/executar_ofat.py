"""Executa o OFAT completo: gera as entradas, simula e cria os datasets."""
import subprocess

import ofat

ofat.gerar_entradas()
subprocess.run(["make", "run", "EXP=cb-smarthome/main-ofat"], cwd=ofat.RAIZ.parents[3], check=True)
ofat.gerar_datasets()
