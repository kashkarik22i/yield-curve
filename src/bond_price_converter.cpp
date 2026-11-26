#include "bond_price_converter.hpp"

#include "csv.hpp"

#include <cmath>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <ostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace bond_price {
namespace {

struct Date {
    int year;
    unsigned month;
    unsigned day;
};

bool operator<(const Date& left, const Date& right) {
    if (left.year != right.year) {
        return left.year < right.year;
    }
    if (left.month != right.month) {
        return left.month < right.month;
    }
    return left.day < right.day;
}

bool operator==(const Date& left, const Date& right) {
    return left.year == right.year && left.month == right.month &&
           left.day == right.day;
}

bool is_leap_year(int year) {
    return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}

unsigned days_in_month(int year, unsigned month) {
    static constexpr unsigned days[] = {
        31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (month == 2 && is_leap_year(year)) {
        return 29;
    }
    return days[month - 1];
}

Date parse_date(const std::string& value, const std::string& column) {
    Date date{};
    char first_separator = '\0';
    char second_separator = '\0';
    std::istringstream input(value);
    if (!(input >> date.year >> first_separator >> date.month >>
          second_separator >> date.day) ||
        first_separator != '-' || second_separator != '-' ||
        date.month < 1 || date.month > 12 || date.day < 1 ||
        date.day > days_in_month(date.year, date.month)) {
        throw std::invalid_argument(column + " is not YYYY-MM-DD: " + value);
    }
    return date;
}

Date parse_maturity_date(const std::string& value) {
    static constexpr const char* months[] = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun",
        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    std::istringstream input(value);
    unsigned day = 0;
    std::string month_name;
    int year = 0;
    if (!(input >> day >> month_name >> year)) {
        throw std::invalid_argument("MATURITY is invalid: " + value);
    }
    unsigned month = 0;
    for (unsigned index = 0; index < 12; ++index) {
        if (month_name == months[index]) {
            month = index + 1;
            break;
        }
    }
    if (month == 0 || day == 0 || day > days_in_month(year, month)) {
        throw std::invalid_argument("MATURITY is invalid: " + value);
    }
    return {year, month, day};
}

long long days_from_civil(Date date) {
    int year = date.year - (date.month <= 2);
    const int era = (year >= 0 ? year : year - 399) / 400;
    const unsigned year_of_era = static_cast<unsigned>(year - era * 400);
    const unsigned day_of_year =
        (153 * (date.month + (date.month > 2 ? -3 : 9)) + 2) / 5 +
        date.day - 1;
    const unsigned day_of_era =
        year_of_era * 365 + year_of_era / 4 - year_of_era / 100 + day_of_year;
    return static_cast<long long>(era) * 146097 +
           static_cast<long long>(day_of_era) - 719468;
}

Date subtract_months(Date date, int months) {
    const int absolute_month = date.year * 12 +
                               static_cast<int>(date.month) - 1 - months;
    date.year = absolute_month / 12;
    date.month = static_cast<unsigned>(absolute_month % 12) + 1;
    date.day = std::min(date.day, days_in_month(date.year, date.month));
    return date;
}

double parse_percent(const std::string& value, const std::string& column) {
    if (value.empty() || value.back() != '%') {
        throw std::invalid_argument(column + " is not a percentage: " + value);
    }
    const std::string number = value.substr(0, value.size() - 1);
    std::size_t parsed_characters = 0;
    const double result = std::stod(number, &parsed_characters);
    if (parsed_characters != number.size()) {
        throw std::invalid_argument(column + " is not a percentage: " + value);
    }
    return result / 100.0;
}

struct PriceResult {
    double dirty_price;
    double accrued_coupon;
};

PriceResult bond_price(double coupon_rate, double ytm, Date as_of, Date issued,
                       Date maturity, double face_value, int frequency) {
    if (maturity < issued || maturity < as_of) {
        throw std::invalid_argument("bond maturity is before the valuation date");
    }

    const double coupon = face_value * coupon_rate / frequency;
    const int coupon_interval_months = 12 / frequency;
    std::vector<Date> future_coupon_dates;
    Date next_coupon = maturity;
    Date previous_coupon = maturity;
    for (int years_back = 0;; ++years_back) {
        const Date coupon_date =
            subtract_months(maturity, years_back * coupon_interval_months);
        if (coupon_date < as_of) {
            previous_coupon = coupon_date;
            break;
        }
        if (coupon_date < issued) {
            break;
        }
        next_coupon = coupon_date;
        future_coupon_dates.push_back(coupon_date);
    }

    if (future_coupon_dates.empty()) {
        throw std::invalid_argument("no coupon dates after valuation date");
    }
    std::reverse(future_coupon_dates.begin(), future_coupon_dates.end());

    const double current_period_days =
        static_cast<double>(days_from_civil(next_coupon) -
                            days_from_civil(previous_coupon));
    const double periods_to_next =
        static_cast<double>(days_from_civil(next_coupon) -
                            days_from_civil(as_of)) /
        current_period_days;
    double price = 0.0;
    for (std::size_t index = 0; index < future_coupon_dates.size(); ++index) {
        const Date coupon_date = future_coupon_dates[index];
        const double coupon_periods =
            periods_to_next + static_cast<double>(index);
        const double cash_flow =
            coupon + (coupon_date == maturity ? face_value : 0.0);
        price += cash_flow /
                 std::pow(1.0 + ytm / frequency, coupon_periods);
    }

    double accrued_coupon = 0.0;
    if (coupon > 0.0 && previous_coupon < as_of) {
        const double elapsed_days =
            static_cast<double>(days_from_civil(as_of) -
                                days_from_civil(previous_coupon));
        accrued_coupon = coupon * elapsed_days / current_period_days;
    }
    return {price, accrued_coupon};
}

std::string format_number(double value) {
    std::ostringstream formatted;
    formatted << std::fixed << std::setprecision(6) << value;
    return formatted.str();
}

}  // namespace

ProcessingStats convert_bond_ytm_to_price(const std::string& input_path,
                                          const std::string& output_path,
                                          double face_value,
                                          int coupon_frequency,
                                          const std::string& as_of_value,
                                          std::ostream& warnings) {
    if (!std::isfinite(face_value) || face_value <= 0.0) {
        throw std::invalid_argument("face value must be positive");
    }
    if (coupon_frequency <= 0 || 12 % coupon_frequency != 0) {
        throw std::invalid_argument(
            "coupon frequency must be a positive divisor of 12");
    }

    const Date as_of = parse_date(as_of_value, "as-of date");
    csv::Reader input(input_path);
    const csv::Row& header = input.header();
    const std::size_t coupon_column = csv::column_index(header, "COUPON");
    const std::size_t ytm_column = csv::column_index(header, "YTM");
    const std::size_t maturity_column = csv::column_index(header, "MATURITY");
    const std::size_t issued_column = csv::column_index(header, "ISSUED");
    const std::size_t rate_column = csv::column_index(header, "RATE");

    const std::filesystem::path output_file(output_path);
    if (output_file.has_parent_path()) {
        std::filesystem::create_directories(output_file.parent_path());
    }
    std::ofstream output(output_file);
    if (!output) {
        throw std::runtime_error("unable to open output file: " + output_path);
    }

    csv::Row output_header = header;
    output_header.push_back("PRICE");
    output_header.push_back("QUOTED PRICE");
    csv::write_row(output, output_header);

    ProcessingStats stats;
    csv::Row row;
    while (input.next(row)) {
        ++stats.rows_read;
        try {
            const double coupon_rate = parse_percent(row[coupon_column], "COUPON");
            const double ytm = parse_percent(row[ytm_column], "YTM");
            const Date issued = parse_date(row[issued_column], "ISSUED");
            const Date maturity = parse_maturity_date(row[maturity_column]);
            if (row[rate_column] != "Fixed" && row[rate_column] != "Zero coupon") {
                throw std::invalid_argument("unsupported RATE: " + row[rate_column]);
            }

            const PriceResult prices =
                bond_price(coupon_rate, ytm, as_of, issued, maturity,
                           face_value, coupon_frequency);
            const double quoted_price =
                prices.dirty_price - prices.accrued_coupon;
            if (!std::isfinite(prices.dirty_price) ||
                !std::isfinite(quoted_price)) {
                throw std::invalid_argument("computed price is not finite");
            }
            row.push_back(format_number(prices.dirty_price));
            row.push_back(format_number(quoted_price));
            csv::write_row(output, row);
            ++stats.rows_written;
        } catch (const std::exception& error) {
            warnings << "warning: skipping line " << input.line_number()
                     << ": " << error.what() << '\n';
        }
    }

    return stats;
}

}  // namespace bond_price
