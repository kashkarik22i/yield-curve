#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using Row = std::vector<std::string>;

Row parse_csv_line(const std::string& line) {
    Row fields;
    std::string field;
    bool quoted = false;

    for (std::size_t i = 0; i < line.size(); ++i) {
        const char current = line[i];
        if (current == '"') {
            if (quoted && i + 1 < line.size() && line[i + 1] == '"') {
                field += '"';
                ++i;
            } else {
                quoted = !quoted;
            }
        } else if (current == ',' && !quoted) {
            fields.push_back(field);
            field.clear();
        } else {
            field += current;
        }
    }

    if (quoted) {
        throw std::runtime_error("unterminated quoted field");
    }

    fields.push_back(field);
    return fields;
}

std::size_t column_index(const Row& header, const std::string& name) {
    for (std::size_t index = 0; index < header.size(); ++index) {
        if (header[index] == name) {
            return index;
        }
    }
    throw std::runtime_error("required column not found: " + name);
}

double parse_number(const std::string& value) {
    std::size_t parsed_characters = 0;
    const double result = std::stod(value, &parsed_characters);
    if (parsed_characters != value.size()) {
        throw std::invalid_argument("not a number");
    }
    return result;
}

std::string curve_name(const std::string& instrument) {
    if (instrument == "G_N_A") {
        return "GNA";
    }
    if (instrument == "G_N_C") {
        return "GNC";
    }
    throw std::runtime_error("unexpected instrument: " + instrument);
}

void write_clean_row(std::ofstream& output, const std::string& maturity,
                     double value, const std::string& curve) {
    output << maturity << ',' << std::setprecision(15) << value << ',' << curve
           << '\n';
}

void process_csv(const std::string& input_path, const std::string& output_path) {
    std::ifstream input(input_path);
    if (!input) {
        throw std::runtime_error("unable to open input file: " + input_path);
    }

    const std::filesystem::path output_file(output_path);
    if (output_file.has_parent_path()) {
        std::filesystem::create_directories(output_file.parent_path());
    }

    std::ofstream output(output_file);
    if (!output) {
        throw std::runtime_error("unable to open output file: " + output_path);
    }
    output << "maturity,value,curve\n";

    std::string line;
    if (!std::getline(input, line)) {
        throw std::runtime_error("input file is empty");
    }

    const Row header = parse_csv_line(line);
    const std::size_t type_column = column_index(header, "DATA_TYPE_FM");
    const std::size_t value_column = column_index(header, "OBS_VALUE");
    const std::size_t instrument_column =
        column_index(header, "INSTRUMENT_FM");

    std::size_t rows_read = 0;
    std::size_t rows_written = 0;
    std::size_t line_number = 1;

    while (std::getline(input, line)) {
        ++line_number;
        if (line.empty()) {
            continue;
        }

        const Row row = parse_csv_line(line);
        if (row.size() != header.size()) {
            throw std::runtime_error("line " + std::to_string(line_number) +
                                     " has " + std::to_string(row.size()) +
                                     " columns; expected " +
                                     std::to_string(header.size()));
        }
        ++rows_read;

        const std::string& data_type = row[type_column];
        if (data_type.rfind("PY_", 0) != 0) {
            continue;
        }
        if (row[value_column].empty()) {
            std::cerr << "warning: skipping empty OBS_VALUE on line "
                      << line_number << '\n';
            continue;
        }

        try {
            write_clean_row(output, data_type.substr(3),
                            parse_number(row[value_column]),
                            curve_name(row[instrument_column]));
            ++rows_written;
        } catch (const std::exception& error) {
            std::cerr << "warning: skipping line " << line_number << ": "
                      << error.what() << '\n';
        }
    }

    std::cout << "Read " << rows_read << " rows and wrote " << rows_written
              << " par-yield rows to " << output_path << '\n';
}

}  // namespace

int main(int argc, char* argv[]) {
    if (argc != 3) {
        std::cerr << "Usage: " << argv[0]
                  << " <raw-input.csv> <processed-output.csv>\n";
        return 2;
    }

    try {
        process_csv(argv[1], argv[2]);
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << '\n';
        return 1;
    }

    return 0;
}
