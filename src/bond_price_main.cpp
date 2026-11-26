#include "bond_price_converter.hpp"

#include <cstdlib>
#include <iostream>
#include <stdexcept>

int main(int argc, char* argv[]) {
    if (argc < 3 || argc > 6) {
        std::cerr << "Usage: " << argv[0]
                  << " <bonds-clean.csv> <prices.csv> [face-value]"
                     " [coupon-frequency] [as-of YYYY-MM-DD]\n";
        return 2;
    }

    try {
        const double face_value = argc >= 4 ? std::stod(argv[3]) : 100.0;
        const int coupon_frequency = argc >= 5 ? std::stoi(argv[4]) : 1;
        const std::string as_of = argc >= 6 ? argv[5] : "2026-11-26";
        const bond_price::ProcessingStats stats =
            bond_price::convert_bond_ytm_to_price(
                argv[1], argv[2], face_value, coupon_frequency, as_of, std::cerr);
        std::cout << "Read " << stats.rows_read << " rows and wrote "
                  << stats.rows_written << " priced rows to " << argv[2]
                  << '\n';
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << '\n';
        return 1;
    }

    return 0;
}
