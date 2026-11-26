#include "csv.hpp"

#include <ostream>
#include <stdexcept>

namespace csv {

Row parse_line(const std::string& line) {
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

void write_row(std::ostream& output, const Row& row) {
    for (std::size_t index = 0; index < row.size(); ++index) {
        if (index != 0) {
            output << ',';
        }

        const std::string& field = row[index];
        const bool needs_quotes =
            field.find_first_of(",\"\n\r") != std::string::npos;
        if (needs_quotes) {
            output << '"';
            for (const char character : field) {
                if (character == '"') {
                    output << '"';
                }
                output << character;
            }
            output << '"';
        } else {
            output << field;
        }
    }
    output << '\n';
}

Reader::Reader(const std::string& input_path) : input_(input_path) {
    if (!input_) {
        throw std::runtime_error("unable to open input file: " + input_path);
    }

    std::string line;
    if (!std::getline(input_, line)) {
        throw std::runtime_error("input file is empty");
    }
    header_ = parse_line(line);
}

const Row& Reader::header() const {
    return header_;
}

std::size_t Reader::line_number() const {
    return line_number_;
}

bool Reader::next(Row& row) {
    std::string line;
    while (std::getline(input_, line)) {
        ++line_number_;
        if (!line.empty()) {
            row = parse_line(line);
            if (row.size() != header_.size()) {
                throw std::runtime_error(
                    "line " + std::to_string(line_number_) + " has " +
                    std::to_string(row.size()) + " columns; expected " +
                    std::to_string(header_.size()));
            }
            return true;
        }
    }
    return false;
}

}  // namespace csv
