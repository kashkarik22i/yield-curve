#include "yield_curve_cleaner.hpp"

#include "csv.hpp"

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace yield_curve {
namespace {

double parse_number(const std::string& value) {
    std::size_t parsed_characters = 0;
    const double result = std::stod(value, &parsed_characters);
    if (parsed_characters != value.size()) {
        throw std::invalid_argument("OBS_VALUE is not a number");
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
    throw std::invalid_argument("unexpected instrument: " + instrument);
}

std::string format_number(double value) {
    std::ostringstream formatted;
    formatted << std::setprecision(15) << value;
    return formatted.str();
}

}  // namespace

ProcessingStats clean_yield_curve_data(const std::string& input_path,
                                       const std::string& output_path,
                                       std::ostream& warnings) {
    csv::Reader input(input_path);
    const csv::Row& header = input.header();
    const std::size_t type_column =
        csv::column_index(header, "DATA_TYPE_FM");
    const std::size_t value_column = csv::column_index(header, "OBS_VALUE");
    const std::size_t instrument_column =
        csv::column_index(header, "INSTRUMENT_FM");

    const std::filesystem::path output_file(output_path);
    if (output_file.has_parent_path()) {
        std::filesystem::create_directories(output_file.parent_path());
    }

    std::ofstream output(output_file);
    if (!output) {
        throw std::runtime_error("unable to open output file: " + output_path);
    }
    csv::write_row(output, {"type", "maturity", "value", "curve"});
    output << std::setprecision(15);

    ProcessingStats stats;
    csv::Row row;
    while (input.next(row)) {
        ++stats.rows_read;
        const std::string& data_type = row[type_column];
        const bool is_par_yield = data_type.rfind("PY_", 0) == 0;
        const bool is_svensson_parameter =
            data_type.rfind("BETA", 0) == 0 ||
            data_type.rfind("TAU", 0) == 0;
        if (!is_par_yield && !is_svensson_parameter) {
            continue;
        }
        if (row[value_column].empty()) {
            warnings << "warning: skipping empty OBS_VALUE on line "
                     << input.line_number() << '\n';
            continue;
        }

        try {
            const double value = parse_number(row[value_column]);
            const std::string type = is_par_yield ? "PY" : data_type;
            const std::string maturity =
                is_par_yield ? data_type.substr(3) : "";
            csv::write_row(output,
                           {type, maturity, format_number(value),
                            curve_name(row[instrument_column])});
            ++stats.rows_written;
        } catch (const std::exception& error) {
            warnings << "warning: skipping line " << input.line_number()
                     << ": " << error.what() << '\n';
        }
    }

    return stats;
}

}  // namespace yield_curve
