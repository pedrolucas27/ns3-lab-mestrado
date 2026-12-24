# Análise de sensibilidade do CB (OFAT)

**Objetivo:** medir como cada fator afeta o serviço e identificar limites e trade-offs.

**Método:** a partir de um ponto base, varia-se um fator por vez. Cada configuração roda com o CB no ISS e no gateway; as que não mudam o CB rodam também sem ele. O `gateway_timeout` só varia com o CB no gateway, único cenário em que é usado. Total: 216 simulações.

**Métricas:** `req_sucesso`, `req_degradadas`, `req_falha`, `tr_medio_ms`, `tempo_disponibilidade_ms`, `tempo_indisponibilidade_ms`, `disponibilidade` e `indisponibilidade`.

## Fatores

Tempos em segundos. Configuração em `analises/ofat/ofat.toml`.

| Componente | Fator | Base | Níveis |
| --- | --- | --- | --- |
| EES | `requests_total` | 1000 | 250, 500, 2000, 4000 |
| EES | `request_interval` | 5 | 2, 3, 6, 7, 8, 10, 15 |
| ISS | `camera_timeout` | 0,2 | 0,05, 0,1, 0,15 |
| ISS | `gateway_timeout` | 0,25 | 0,3, 0,5, 1 |
| CS | `initial_energy` | 100 | 40, 60, 80 |
| CS | `energy_capacity` | 100 | 150, 200, 300 |
| CS | `energy_per_capture` | 5 | 2,5, 7,5, 10, 15 |
| CS | `energy_per_transmission` | 10 | 5, 6, 7,5, 12,5, 15, 20 |
| CS | `min_energy_threshold` | 30 | 10, 20, 40, 50 |
| CS | `harvest_value` | 10 | 5, 7,5, 12,5, 15, 20, 25 |
| CS | `harvest_interval` | 10 | 5, 6, 7,5, 8, 9, 15, 20 |
| CS | `recording_interval` | 30 | 10, 15, 20, 60, 120 |
| CB | `open_state_duration` | 60 | 10, 30, 90, 120, 240, 480 |
| CB | `window_duration` | 120 | 30, 60, 90, 180, 240, 480 |
| CB | `failure_rate_threshold` | 0,5 | 0,3, 0,4, 0,55, 0,6, 0,65, 0,7 |
| CB | `minimum_number_of_calls` | 10 | 5, 20, 40, 60 |
| CB | `permitted_calls_in_half_open` | 5 | 3, 6, 9, 15 |
| CB | `fallback` | `masking` | `fail_fast` |

Na base, ~58% das requisições falham sem CB, o que deixa espaço para ele atuar.

## Execução

Na raiz do repositório:

```bash
python3 experiments/cb-smarthome/analises/ofat/executar_ofat.py   # entradas, simulação e dataset
```

Resultado em `analises/ofat/datasets/dataset-ofat.csv`: uma linha por simulação, com os valores dos fatores e as métricas.

Em `analises/ofat/results/<fator>.csv` há um dataset por fator, com as métricas por cenário e nível (`base` = 1 no ponto base).

Em `analises/ofat/results/influencia.csv` está o efeito de cada fator em cada métrica, por cenário, do mais para o menos influente: extremos observados, níveis em que ocorrem, amplitude (máximo − mínimo) e amplitude em % do valor base.

## Limitações

As contagens (`req_*`) e os tempos (`tempo_*`) são absolutos: crescem com `requests_total`, e os tempos também com `request_interval`, porque mudam o tamanho do experimento. Para esses dois fatores, use `disponibilidade` e `indisponibilidade`, que são proporções; para as requisições, divida por `requests_total`.

A amplitude depende da faixa de níveis testada em cada fator.

O OFAT não mede interações. As conclusões valem em torno do ponto base, e a simulação é determinística, sem intervalo de confiança.
