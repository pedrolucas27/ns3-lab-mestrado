#include "dataset-loader.h"

#include <fstream>
#include <sstream>
#include <stdexcept>

namespace ns3 {

namespace {

// Remove espaços das pontas.
std::string trim(const std::string& s) {
    const char* ws = " \t\r\n";
    size_t begin = s.find_first_not_of(ws);
    if (begin == std::string::npos) {
        return "";
    }
    size_t end = s.find_last_not_of(ws);
    return s.substr(begin, end - begin + 1);
}

// Separa uma linha em campos.
std::vector<std::string> split(const std::string& line, char sep = ',') {
    std::vector<std::string> fields;
    std::stringstream ss(line);
    std::string field;
    while (std::getline(ss, field, sep)) {
        fields.push_back(trim(field));
    }
    if (!line.empty() && line.back() == sep) {
        fields.push_back("");
    }
    return fields;
}

} // namespace

const std::string& get_field(const CsvRow& row, const std::string& column, const std::string& path) {
    auto it = row.find(column);
    if (it == row.end()) {
        throw std::runtime_error("Coluna '" + column + "' ausente em " + path);
    }
    return it->second;
}

double get_double(const CsvRow& row, const std::string& column, const std::string& path) {
    const std::string& value = get_field(row, column, path);
    try {
        size_t pos = 0;
        double d = std::stod(value, &pos);
        if (pos != value.size()) {
            throw std::invalid_argument(value);
        }
        return d;
    } catch (const std::exception&) {
        throw std::runtime_error("Valor inválido '" + value + "' na coluna '" + column + "' em " + path);
    }
}

int get_int(const CsvRow& row, const std::string& column, const std::string& path) {
    const std::string& value = get_field(row, column, path);
    try {
        size_t pos = 0;
        int i = std::stoi(value, &pos);
        if (pos != value.size()) {
            throw std::invalid_argument(value);
        }
        return i;
    } catch (const std::exception&) {
        throw std::runtime_error("Valor inteiro inválido '" + value + "' na coluna '" + column + "' em " + path);
    }
}

std::vector<CsvRow> read_csv(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        throw std::runtime_error("Não foi possível abrir o CSV: " + path);
    }

    std::string line;
    std::vector<std::string> header;
    while (header.empty() && std::getline(file, line)) {
        if (!trim(line).empty()) {
            header = split(trim(line));
        }
    }
    if (header.empty()) {
        throw std::runtime_error("CSV vazio: " + path);
    }

    std::vector<CsvRow> rows;
    int line_number = 1;
    while (std::getline(file, line)) {
        ++line_number;
        line = trim(line);
        if (line.empty()) {
            continue;
        }

        std::vector<std::string> fields = split(line);
        if (fields.size() != header.size()) {
            throw std::runtime_error(
                path + ":" + std::to_string(line_number) + ": esperadas " + std::to_string(header.size()) +
                " colunas, encontradas " + std::to_string(fields.size()));
        }

        CsvRow row;
        for (size_t i = 0; i < header.size(); ++i) {
            row[header[i]] = fields[i];
        }
        rows.push_back(row);
    }
    return rows;
}

} // namespace ns3
