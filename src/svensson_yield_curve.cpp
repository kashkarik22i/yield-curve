#include "svensson_yield_curve.hpp"

#include "bond.hpp"

#include <cmath>
#include <stdexcept>

namespace bond_price {
namespace {

double loading(double time_to_maturity_years, double tau) {
    if (time_to_maturity_years == 0.0) {
        return 1.0;
    }

    const double ratio = time_to_maturity_years / tau;
    return -std::expm1(-ratio) / ratio;
}

double curvature_loading(double time_to_maturity_years, double tau) {
    if (time_to_maturity_years == 0.0) {
        return 0.0;
    }

    const double ratio = time_to_maturity_years / tau;
    const double exponential = std::exp(-ratio);
    return -std::expm1(-ratio) / ratio - exponential;
}

}  // namespace

SvenssonYieldCurve::SvenssonYieldCurve(double beta0, double beta1,
                                       double beta2, double beta3, double tau1,
                                       double tau2)
    : beta0_(beta0),
      beta1_(beta1),
      beta2_(beta2),
      beta3_(beta3),
      tau1_(tau1),
      tau2_(tau2) {
    if (!std::isfinite(beta0_) || !std::isfinite(beta1_) ||
        !std::isfinite(beta2_) || !std::isfinite(beta3_)) {
        throw std::invalid_argument("Svensson beta parameters must be finite");
    }
    if (!std::isfinite(tau1_) || !std::isfinite(tau2_) || tau1_ <= 0.0 ||
        tau2_ <= 0.0) {
        throw std::invalid_argument(
            "Svensson tau parameters must be finite and positive");
    }
}

double SvenssonYieldCurve::zero_rate(const Bond& bond) const {
    return zero_rate(bond.time_to_maturity_years());
}

double SvenssonYieldCurve::price(const Bond& bond) const {
    const double dirty_price = bond.price_from_zero_rate(
                    [this](double years_to_payment) {
                        return zero_rate(years_to_payment);
                    })
        .dirty_price;
    if (!std::isfinite(dirty_price) || dirty_price <= 0.0) {
        throw std::invalid_argument("computed Svensson price is not positive");
    }
    return dirty_price;
}

double SvenssonYieldCurve::yield(const Bond& bond) const {
    return zero_rate(bond);
}

double SvenssonYieldCurve::zero_rate(double time_to_maturity_years) const {
    if (!std::isfinite(time_to_maturity_years) ||
        time_to_maturity_years < 0.0) {
        throw std::invalid_argument(
            "time to maturity must be finite and non-negative");
    }

    const double level_loading = loading(time_to_maturity_years, tau1_);
    const double first_curvature =
        curvature_loading(time_to_maturity_years, tau1_);
    const double second_curvature =
        curvature_loading(time_to_maturity_years, tau2_);
    return beta0_ + beta1_ * level_loading + beta2_ * first_curvature +
           beta3_ * second_curvature;
}

double SvenssonYieldCurve::yield(double time_to_maturity_years) const {
    return zero_rate(time_to_maturity_years);
}

}  // namespace bond_price
