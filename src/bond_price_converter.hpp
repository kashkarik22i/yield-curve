#pragma once

#include <cstddef>
#include <iosfwd>
#include <string>

namespace bond_price {

struct ProcessingStats {
    std::size_t rows_read = 0;
    std::size_t rows_written = 0;
};

ProcessingStats convert_bond_ytm_to_price(const std::string& input_path,
                                          const std::string& output_path,
                                          double face_value,
                                          int coupon_frequency,
                                          const std::string& as_of,
                                          std::ostream& warnings);

}  // namespace bond_price
