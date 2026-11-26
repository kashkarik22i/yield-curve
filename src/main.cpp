#include "yield_curve_cleaner.hpp"

#include <iostream>

int main(int argc, char* argv[]) {
    if (argc != 3) {
        std::cerr << "Usage: " << argv[0]
                  << " <raw-input.csv> <processed-output.csv>\n";
        return 2;
    }

    try {
        const yield_curve::ProcessingStats stats =
            yield_curve::clean_yield_curve_data(argv[1], argv[2], std::cerr);
        std::cout << "Read " << stats.rows_read << " rows and wrote "
                  << stats.rows_written << " cleaned rows to " << argv[2]
                  << '\n';
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << '\n';
        return 1;
    }

    return 0;
}
