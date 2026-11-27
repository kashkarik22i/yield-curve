#include "bond.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <stdexcept>

namespace bond_price {
namespace {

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

long long days_from_civil(Date date) {
    const std::chrono::year_month_day calendar_date{
        std::chrono::year{date.year},
        std::chrono::month{date.month},
        std::chrono::day{date.day}};
    return std::chrono::sys_days{calendar_date}.time_since_epoch().count();
}

Date subtract_months(Date date, int months) {
    const int absolute_month = date.year * 12 +
                               static_cast<int>(date.month) - 1 - months;
    date.year = absolute_month / 12;
    date.month = static_cast<unsigned>(absolute_month % 12) + 1;
    date.day = std::min(date.day, days_in_month(date.year, date.month));
    return date;
}

}  // namespace

Bond::Bond(double coupon_rate, double ytm, Date as_of, Date issued,
           Date maturity, double face_value, int frequency)
    : coupon_rate_(coupon_rate),
      ytm_(ytm),
      as_of_(as_of),
      issued_(issued),
      maturity_(maturity),
      face_value_(face_value),
      frequency_(frequency),
      previous_coupon_(maturity),
      next_coupon_(maturity),
      accrued_days_(0),
      coupon_period_days_(0) {
    if (!std::isfinite(face_value_) || face_value_ <= 0.0) {
        throw std::invalid_argument("face value must be positive");
    }
    if (frequency_ <= 0 || 12 % frequency_ != 0) {
        throw std::invalid_argument(
            "coupon frequency must be a positive divisor of 12");
    }
    if (maturity_ < issued_ || maturity_ < as_of_) {
        throw std::invalid_argument("bond maturity is before the valuation date");
    }

    const int coupon_interval_months = 12 / frequency_;
    for (int years_back = 0;; ++years_back) {
        const Date coupon_date =
            subtract_months(maturity_, years_back * coupon_interval_months);
        if (coupon_date < as_of_) {
            previous_coupon_ = coupon_date;
            break;
        }
        if (coupon_date < issued_) {
            break;
        }
        next_coupon_ = coupon_date;
        coupon_dates_.push_back(coupon_date);
    }

    if (coupon_dates_.empty()) {
        throw std::invalid_argument("no coupon dates after valuation date");
    }

    std::reverse(coupon_dates_.begin(), coupon_dates_.end());
    coupon_period_days_ = static_cast<int>(
        days_from_civil(next_coupon_) - days_from_civil(previous_coupon_));
    if (previous_coupon_ < as_of_) {
        accrued_days_ = static_cast<int>(
            days_from_civil(as_of_) - days_from_civil(previous_coupon_));
    }
}

const std::vector<Date>& Bond::coupon_dates() const {
    return coupon_dates_;
}

Date Bond::previous_coupon_date() const {
    return previous_coupon_;
}

Date Bond::next_coupon_date() const {
    return next_coupon_;
}

int Bond::accrued_days() const {
    return accrued_days_;
}

int Bond::coupon_period_days() const {
    return coupon_period_days_;
}

double Bond::time_to_maturity_years() const {
    return static_cast<double>(days_from_civil(maturity_) -
                               days_from_civil(as_of_)) /
           365.25;
}

BondComputation Bond::price() const {
    const double coupon = face_value_ * coupon_rate_ / frequency_;
    const double periods_to_next =
        static_cast<double>(days_from_civil(next_coupon_) -
                            days_from_civil(as_of_)) /
        coupon_period_days_;
    double dirty_price = 0.0;
    double duration_numerator = 0.0;
    for (std::size_t index = 0; index < coupon_dates_.size(); ++index) {
        const Date coupon_date = coupon_dates_[index];
        const double coupon_periods =
            periods_to_next + static_cast<double>(index);
        const double cash_flow =
            coupon + (coupon_date == maturity_ ? face_value_ : 0.0);
        const double present_value =
            cash_flow / std::pow(1.0 + ytm_ / frequency_, coupon_periods);
        dirty_price += present_value;
        duration_numerator +=
            (coupon_periods / frequency_) * present_value;
    }

    double accrued_coupon = 0.0;
    if (coupon > 0.0 && accrued_days_ > 0) {
        accrued_coupon =
            coupon * accrued_days_ / coupon_period_days_;
    }
    if (dirty_price <= 0.0) {
        throw std::invalid_argument("computed price is not positive");
    }
    return {dirty_price, accrued_coupon, duration_numerator / dirty_price};
}

}  // namespace bond_price
