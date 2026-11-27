#include "bond.hpp"
#include "csv.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {

using bond_price::Date;
using bond_price::Bond;

bool is_leap_year(int year) {
    return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}

unsigned days_in_month(int year, unsigned month) {
    static constexpr unsigned days[] = {
        31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return month == 2 && is_leap_year(year) ? 29 : days[month - 1];
}

Date parse_date(const std::string& value) {
    Date date{};
    char first_separator = '\0';
    char second_separator = '\0';
    std::istringstream input(value);
    if (!(input >> date.year >> first_separator >> date.month >>
          second_separator >> date.day) ||
        first_separator != '-' || second_separator != '-' ||
        date.month < 1 || date.month > 12 || date.day < 1 ||
        date.day > days_in_month(date.year, date.month)) {
        throw std::invalid_argument("invalid date: " + value);
    }
    return date;
}

Date parse_maturity(const std::string& value) {
    static constexpr const char* months[] = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun",
        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    std::istringstream input(value);
    unsigned day = 0;
    std::string month_name;
    int year = 0;
    if (!(input >> day >> month_name >> year)) {
        throw std::invalid_argument("invalid maturity: " + value);
    }
    unsigned month = 0;
    for (unsigned index = 0; index < 12; ++index) {
        if (month_name == months[index]) {
            month = index + 1;
            break;
        }
    }
    if (month == 0 || day == 0 || day > days_in_month(year, month)) {
        throw std::invalid_argument("invalid maturity: " + value);
    }
    return {year, month, day};
}

double parse_percent(const std::string& value) {
    if (value.empty() || value.back() != '%') {
        throw std::invalid_argument("invalid percentage: " + value);
    }
    return std::stod(value.substr(0, value.size() - 1)) / 100.0;
}

}  // namespace

int main(int argc, char* argv[]) {
    if (argc < 2 || argc > 5) {
        std::cerr << "Usage: " << argv[0]
                  << " <bonds-clean.csv> [as-of YYYY-MM-DD] [face-value]"
                     " [coupon-frequency]\n";
        return 2;
    }

    try {
        const Date as_of = parse_date(argc >= 3 ? argv[2] : "2026-11-26");
        const double face_value = argc >= 4 ? std::stod(argv[3]) : 100.0;
        const int frequency = argc >= 5 ? std::stoi(argv[4]) : 1;
        csv::Reader input(argv[1]);
        const csv::Row& header = input.header();
        const std::size_t coupon_column =
            csv::column_index(header, "COUPON");
        const std::size_t ytm_column = csv::column_index(header, "YTM");
        const std::size_t maturity_column =
            csv::column_index(header, "MATURITY");
        const std::size_t issued_column = csv::column_index(header, "ISSUED");

        constexpr double yield_tolerance = 1.0e-10;
        constexpr double dirty_price_tolerance = 1.0e-10;
        std::size_t rows = 0;
        double maximum_yield_error = 0.0;
        double maximum_price_error = 0.0;
        csv::Row row;
        while (input.next(row)) {
            ++rows;
            const double expected_yield = parse_percent(row[ytm_column]);
            const Bond bond(
                parse_percent(row[coupon_column]), expected_yield, as_of,
                parse_date(row[issued_column]), parse_maturity(row[maturity_column]),
                face_value, frequency);
            const double dirty_price = bond.price().dirty_price;
            const double recovered_yield =
                bond.yield_from_dirty_price(dirty_price);
            const Bond reconstructed(
                parse_percent(row[coupon_column]), recovered_yield, as_of,
                parse_date(row[issued_column]), parse_maturity(row[maturity_column]),
                face_value, frequency);
            const double reconstructed_price =
                reconstructed.price().dirty_price;
            maximum_yield_error =
                std::max(maximum_yield_error,
                         std::abs(recovered_yield - expected_yield));
            maximum_price_error =
                std::max(maximum_price_error,
                         std::abs(reconstructed_price - dirty_price));
        }

        std::cout << std::setprecision(17) << "Checked " << rows
                  << " bonds; max yield error=" << maximum_yield_error
                  << ", max dirty-price error=" << maximum_price_error
                  << " (tolerances: " << yield_tolerance << ", "
                  << dirty_price_tolerance << ")\n";
        return maximum_yield_error <= yield_tolerance &&
                       maximum_price_error <= dirty_price_tolerance
                   ? 0
                   : 1;
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << '\n';
        return 1;
    }
}
