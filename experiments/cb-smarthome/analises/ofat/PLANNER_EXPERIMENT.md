# Análise de sensibilidade do CB (OFAT)

Mede como cada fator afeta o serviço em cinco cenários.

## Cenários

| Cenário | Estratégia | Fallback | Resumo em `results/` |
| --- | --- | --- | --- |
| 1 | Sem CB | – | `resumo_sem_cb.csv` |
| 2 | CB em um nó adicional (gateway) | `masking`: devolve o último resultado válido | `resumo_gateway_cb_masking.csv` |
| 3 | CB em um nó adicional (gateway) | `fail_fast`: devolve o erro original | `resumo_gateway_cb_fail_fast.csv` |
| 4 | CB no nó chamador (ISS) | `masking`: devolve o último resultado válido | `resumo_iss_cb_masking.csv` |
| 5 | CB no nó chamador (ISS) | `fail_fast`: devolve o erro original | `resumo_iss_cb_fail_fast.csv` |

## O que é o OFAT

OFAT (*One-Factor-at-a-Time*) é uma análise de sensibilidade que varia um fator por vez:

1. Define-se um ponto base, com um valor de referência para cada fator.
2. Um fator percorre seus níveis enquanto os demais ficam no valor base.
3. O impacto do fator em cada métrica é a amplitude: o maior menos o menor valor observado entre os níveis testados, incluindo a base.

Quanto maior a amplitude, mais a métrica responde ao fator na faixa testada. Isso ajuda a escolher quais fatores levar para um experimento fatorial (DOE), que mede também as interações entre eles, o que o OFAT não faz.

## Métricas

| Métrica | Significado |
| --- | --- |
| `tx_req_sucesso` | proporção de requisições atendidas com sucesso |
| `tx_req_falha` | proporção de requisições com falha |
| `tx_req_degradadas` | proporção de requisições atendidas pelo fallback do CB |
| `tr_medio_ms` | tempo médio de resposta, em ms |
| `disponibilidade` | proporção do tempo em que o serviço esteve disponível |
| `indisponibilidade` | proporção do tempo em que o serviço esteve indisponível |

## Configuração

Os fatores, o valor base e os níveis ficam em `ofat.toml`. Para simular só alguns fatores, preencha a lista `fatores`.

O tipo de fallback do CB (`fallbacks`) não varia como fator: fica fixo, e cada tipo (`masking` e `fail_fast`) tem um OFAT completo, com o seu próprio ponto base.

## Execução

Na raiz do repositório:

```bash
python3 experiments/cb-smarthome/analises/ofat/executar_ofat.py   # entradas, simulação e resultados
python3 experiments/cb-smarthome/analises/ofat/ofat.py            # só refaz os resultados, sem simular
```

## Resultados

| Arquivo | Conteúdo |
| --- | --- |
| `results/resumo_sem_cb.csv` e `results/resumo_<cenario>_<fallback>.csv` | amplitude (máximo − mínimo) de cada métrica, por componente e fator |
| `results/<fator>.csv` | métricas por cenário, fallback e nível do fator (`base` = 1 no ponto base) |
| `datasets/dataset-ofat.csv` | todas as simulações, com fatores e métricas |
