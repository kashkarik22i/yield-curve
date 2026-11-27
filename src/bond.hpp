#pragma once

#include <cstddef>
#include <vector>

namespace bond_price {

struct Date {
    int year;
    unsigned month;
    unsigned day;
};

struct BondComputation {
    double dirty_price;
    double accrued_coupon;
    double macaulay_duration;
};

class Bond {
public:
    Bond(double coupon_rate, double ytm, Date as_of, Date issued,
         Date maturity, double face_value, int frequency);

    const std::vector<Date>& coupon_dates() const;
    Date previous_coupon_date() const;
    Date next_coupon_date() const;
    int accrued_days() const;
    int coupon_period_days() const;
    double time_to_maturity_years() const;

    BondComputation price() const;

private:
    double coupon_rate_;
    double ytm_;
    Date as_of_;
    Date issued_;
    Date maturity_;
    double face_value_;
    int frequency_;
    std::vector<Date> coupon_dates_;
    Date previous_coupon_;
    Date next_coupon_;
    int accrued_days_;
    int coupon_period_days_;
};

}  // namespace bond_price
