#pragma once

namespace bond_price {

class Bond;

class SvenssonYieldCurve {
public:
    SvenssonYieldCurve(double beta0, double beta1, double beta2, double beta3,
                       double tau1, double tau2);

    // Returns the curve-predicted annual zero rate for a bond. This does not
    // use or change the bond's own YTM.
    double zero_rate(const Bond& bond) const;
    double price(const Bond& bond) const;

    // Compatibility name for the zero-rate calculation.
    double yield(const Bond& bond) const;

    // Returns the curve-predicted annual zero rate at a time to maturity.
    double zero_rate(double time_to_maturity_years) const;

    // Compatibility name for the zero-rate calculation.
    double yield(double time_to_maturity_years) const;

private:
    double beta0_;
    double beta1_;
    double beta2_;
    double beta3_;
    double tau1_;
    double tau2_;
};

}  // namespace bond_price
