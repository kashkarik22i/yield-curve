#pragma once

#include <cstddef>
#include <iosfwd>
#include <string>

namespace yield_curve {

struct ProcessingStats {
    std::size_t rows_read = 0;
    std::size_t rows_written = 0;
};

ProcessingStats clean_yield_curve_data(const std::string& input_path,
                                       const std::string& output_path,
                                       std::ostream& warnings);

}  // namespace yield_curve
