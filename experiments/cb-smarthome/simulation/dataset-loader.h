#ifndef DATASET_LOADER_H
#define DATASET_LOADER_H

#include <map>
#include <string>
#include <vector>

namespace ns3 {

// Linha de CSV: coluna -> valor.
using CsvRow = std::map<std::string, std::string>;

// Lê um CSV com cabeçalho.
std::vector<CsvRow> read_csv(const std::string& path);

// Leem e convertem o valor de uma coluna.
const std::string& get_field(const CsvRow& row, const std::string& column, const std::string& path);
double get_double(const CsvRow& row, const std::string& column, const std::string& path);
int get_int(const CsvRow& row, const std::string& column, const std::string& path);

} // namespace ns3

#endif // DATASET_LOADER_H
