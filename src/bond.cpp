#include "bond.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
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
    return price_at_yield(ytm_);
}

BondComputation Bond::price_from_zero_rate(
    const std::function<double(double)>& zero_rate) const {
    if (!zero_rate) {
        throw std::invalid_argument("zero-rate function must be provided");
    }

    const double coupon = face_value_ * coupon_rate_ / frequency_;
    double dirty_price = 0.0;
    double duration_numerator = 0.0;
    for (const Date coupon_date : coupon_dates_) {
        const double years_to_payment =
            static_cast<double>(days_from_civil(coupon_date) -
                                days_from_civil(as_of_)) /
            365.25;
        const double rate = zero_rate(years_to_payment);
        if (!std::isfinite(rate)) {
            throw std::invalid_argument("zero rate must be finite");
        }
        const double cash_flow =
            coupon + (coupon_date == maturity_ ? face_value_ : 0.0);
        const double present_value =
            cash_flow / std::pow(1.0 + rate, years_to_payment);
        dirty_price += present_value;
        duration_numerator += years_to_payment * present_value;
    }

    double accrued_coupon = 0.0;
    if (coupon > 0.0 && accrued_days_ > 0) {
        accrued_coupon = coupon * accrued_days_ / coupon_period_days_;
    }
    if (dirty_price <= 0.0) {
        throw std::invalid_argument("computed curve price is not positive");
    }
    return {dirty_price, accrued_coupon, duration_numerator / dirty_price};
}

double Bond::yield_from_dirty_price(double dirty_price) const {
    if (!std::isfinite(dirty_price) || dirty_price <= 0.0) {
        throw std::invalid_argument("dirty price must be positive");
    }

    double lower_bound =
        -static_cast<double>(frequency_) + 1.0e-10;
    double lower_value = price_at_yield(lower_bound).dirty_price - dirty_price;
    double upper_bound = 1.0;
    double upper_value = price_at_yield(upper_bound).dirty_price - dirty_price;
    for (int expansion = 0; expansion < 32 && upper_value > 0.0;
         ++expansion) {
        upper_bound = 2.0 * upper_bound + 1.0;
        upper_value = price_at_yield(upper_bound).dirty_price - dirty_price;
    }
    if (!(lower_value >= 0.0 && upper_value <= 0.0)) {
        throw std::invalid_argument(
            "dirty price is outside the bond's solvable price range");
    }

    for (int iteration = 0; iteration < 200; ++iteration) {
        const double midpoint = 0.5 * (lower_bound + upper_bound);
        const double tolerance =
            2.0 * std::numeric_limits<double>::epsilon() *
                std::abs(midpoint) +
            1.0e-14;
        if (std::abs(upper_bound - lower_bound) <= tolerance) {
            return midpoint;
        }

        const double midpoint_value =
            price_at_yield(midpoint).dirty_price - dirty_price;
        if (midpoint_value == 0.0) {
            return midpoint;
        }
        if ((lower_value > 0.0 && midpoint_value > 0.0) ||
            (lower_value < 0.0 && midpoint_value < 0.0)) {
            lower_bound = midpoint;
            lower_value = midpoint_value;
        } else {
            upper_bound = midpoint;
            upper_value = midpoint_value;
        }
    }

    throw std::runtime_error("yield solver did not converge");
}

double Bond::yield_from_quoted_price(double quoted_price) const {
    if (!std::isfinite(quoted_price) || quoted_price <= 0.0) {
        throw std::invalid_argument("quoted price must be positive");
    }
    return yield_from_dirty_price(quoted_price + price().accrued_coupon);
}

BondComputation Bond::price_at_yield(double yield) const {
    if (!std::isfinite(yield) ||
        yield <= -static_cast<double>(frequency_)) {
        throw std::invalid_argument(
            "yield must be finite and greater than negative frequency");
    }

    return price_from_zero_rate([this, yield](double) {
        return std::pow(1.0 + yield / frequency_, frequency_) - 1.0;
    });
}

}  // namespace bond_price
