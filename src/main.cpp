#include <algorithm>
#include <cstddef>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using Row = std::vector<std::string>;

struct Summary {
    std::size_t row_count = 0;
    std::size_t valid_value_count = 0;
    double minimum = std::numeric_limits<double>::max();
    double maximum = std::numeric_limits<double>::lowest();
    double sum = 0.0;
};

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
    const auto position = std::find(header.begin(), header.end(), name);
    if (position == header.end()) {
        throw std::runtime_error("required column not found: " + name);
    }
    return static_cast<std::size_t>(std::distance(header.begin(), position));
}

double parse_number(const std::string& value) {
    std::size_t parsed_characters = 0;
    const double result = std::stod(value, &parsed_characters);
    if (parsed_characters != value.size()) {
        throw std::invalid_argument("not a number");
    }
    return result;
}

void write_summary(const std::string& output_path,
                   const std::map<std::string, Summary>& summaries) {
    std::ofstream output(output_path);
    if (!output) {
        throw std::runtime_error("unable to open output file: " + output_path);
    }

    output << "TIME_PERIOD,ROW_COUNT,VALID_OBS_VALUE_COUNT,MIN_OBS_VALUE,"
              "MAX_OBS_VALUE,AVERAGE_OBS_VALUE\n";
    output << std::setprecision(15);

    for (const auto& [date, summary] : summaries) {
        output << date << ',' << summary.row_count << ','
               << summary.valid_value_count;
        if (summary.valid_value_count == 0) {
            output << ",,,\n";
        } else {
            output << ',' << summary.minimum << ',' << summary.maximum << ','
                   << summary.sum / summary.valid_value_count << '\n';
        }
    }
}

void process_csv(const std::string& input_path, const std::string& output_path) {
    std::ifstream input(input_path);
    if (!input) {
        throw std::runtime_error("unable to open input file: " + input_path);
    }

    std::string line;
    if (!std::getline(input, line)) {
        throw std::runtime_error("input file is empty");
    }

    const Row header = parse_csv_line(line);
    const std::size_t date_column = column_index(header, "TIME_PERIOD");
    const std::size_t value_column = column_index(header, "OBS_VALUE");
    std::map<std::string, Summary> summaries;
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

        Summary& summary = summaries[row[date_column]];
        ++summary.row_count;
        if (row[value_column].empty()) {
            continue;
        }

        try {
            const double value = parse_number(row[value_column]);
            ++summary.valid_value_count;
            summary.minimum = std::min(summary.minimum, value);
            summary.maximum = std::max(summary.maximum, value);
            summary.sum += value;
        } catch (const std::exception&) {
            std::cerr << "warning: ignoring non-numeric OBS_VALUE on line "
                      << line_number << '\n';
        }
    }

    write_summary(output_path, summaries);
    std::cout << "Processed " << (line_number - 1) << " data rows across "
              << summaries.size() << " time period(s).\n"
              << "Wrote summary to " << output_path << '\n';
}

}  // namespace

int main(int argc, char* argv[]) {
    if (argc != 3) {
        std::cerr << "Usage: " << argv[0]
                  << " <input.csv> <output.csv>\n";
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
