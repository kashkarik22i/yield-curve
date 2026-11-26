#pragma once

#include <cstddef>
#include <fstream>
#include <iosfwd>
#include <string>
#include <vector>

namespace csv {

using Row = std::vector<std::string>;

Row parse_line(const std::string& line);
std::size_t column_index(const Row& header, const std::string& name);
void write_row(std::ostream& output, const Row& row);

class Reader {
public:
    explicit Reader(const std::string& input_path);

    const Row& header() const;
    std::size_t line_number() const;
    bool next(Row& row);

private:
    std::ifstream input_;
    Row header_;
    std::size_t line_number_ = 1;
};

}  // namespace csv
