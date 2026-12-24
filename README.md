# ns-3 Lab Mestrado - Ambiente de Experimentos

Ambiente preparado para desenvolver, compilar e executar simulações com o [ns-3.48](https://www.nsnam.org/) de forma automatizada.

## Pré-requisitos

| Ferramenta | Versão mínima |
|------------|---------------|
| g++ ou clang++ | g++ ≥ 11.1 |
| cmake | ≥ 3.25 |
| python3 | ≥ 3.10 |
| ninja ou make | qualquer |

**Ubuntu/Debian:**

```bash
sudo apt update
sudo apt install g++ cmake python3 ninja-build
```

Verifique com:

```bash
make deps
```

## Primeiro uso

Na raiz do projeto:

```bash
# 1. Configurar o ns-3 (só na primeira vez ou após mudanças estruturais)
make configure

# 2. Compilar simulador + experimentos
make build

# 3. Executar um experimento
make run EXP=cb-smarthome/main
```

Ou tudo de uma vez após clonar o repositório:

```bash
make configure build run EXP=cb-smarthome/main
```

`EXP` é obrigatório: sem ele, `make run` para com uma mensagem de erro. Use `make list` para ver as opções.

## Comandos disponíveis

| Comando | Descrição |
|---------|-----------|
| `make deps` | Verifica dependências instaladas |
| `make configure` | Configura o build do ns-3 |
| `make build` | Compila simulador e experimentos |
| `make run EXP=...` | Compila (se necessário) e executa um experimento |
| `make list` | Lista experimentos em `experiments/` |
| `make clean` | Remove artefatos de compilação |
| `make distclean` | Remove build e cache do CMake |
| `make rebuild` | Reconfigura e recompila do zero |
| `make help` | Mostra todos os comandos |

### Criar e executar um experimento novo

1. Crie uma pasta em `experiments/` com um `main.cc` e um `CMakeLists.txt` (copie o de `experiments/cb-smarthome/`, ajustando os nomes). Cada `.cc` na raiz da pasta vira um executável. `ns-3.48/scratch/experiments` é um link para `experiments/`.
2. Inclua módulos com `"ns3/<modulo>-module.h"` (ex.: `"ns3/applications-module.h"` para eco UDP). Não use includes de sistema como `<udp-echo-helper.h>`.
3. Compile e rode pelo nome **sem** `.cc`:

```bash
make list
make run EXP=meu-experimento/main
```

### Executar um experimento específico

```bash
make run EXP=cb-smarthome/main-ofat
```

### Passar argumentos ao experimento

```bash
make run EXP=circuit-breaker/main RUN_ARGS="--help"
```