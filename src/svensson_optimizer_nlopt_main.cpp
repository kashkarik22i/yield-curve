#include "bond.hpp"
#include "csv.hpp"
#include "svensson_yield_curve.hpp"

#include <nlopt.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using bond_price::Bond;
using bond_price::Date;

struct Observation {
    std::string isin;
    Bond bond;
    double observed_yield;
};

struct Run {
    const std::vector<Observation>& observations;
    std::vector<std::vector<double>> parameters;
    std::vector<double> losses;
};

bool leap(int year) {
    return year % 4 == 0 && (year % 100 != 0 || year % 400 == 0);
}

unsigned month_days(int year, unsigned month) {
    static constexpr unsigned days[] =
        {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return month == 2 && leap(year) ? 29 : days[month - 1];
}

Date date(const std::string& value) {
    Date result{};
    char first = '\0';
    char second = '\0';
    std::istringstream input(value);
    if (!(input >> result.year >> first >> result.month >> second >>
          result.day) ||
        first != '-' || second != '-' || result.month < 1 ||
        result.month > 12 || result.day < 1 ||
        result.day > month_days(result.year, result.month)) {
        throw std::invalid_argument("invalid date: " + value);
    }
    return result;
}

Date maturity(const std::string& value) {
    static constexpr const char* months[] =
        {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
         "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    std::istringstream input(value);
    unsigned day = 0;
    std::string month_name;
    int year = 0;
    if (!(input >> day >> month_name >> year)) {
        throw std::invalid_argument("invalid maturity: " + value);
    }
    unsigned month = 0;
    while (month < 12 && month_name != months[month]) {
        ++month;
    }
    if (month == 12 || day == 0 ||
        day > month_days(year, month + 1)) {
        throw std::invalid_argument("invalid maturity: " + value);
    }
    return {year, month + 1, day};
}

double percent(const std::string& value) {
    if (value.empty() || value.back() != '%') {
        throw std::invalid_argument("invalid percentage: " + value);
    }
    return std::stod(value.substr(0, value.size() - 1)) / 100.0;
}

double loss(const std::vector<double>& x, Run& run, bool record = true) {
    try {
        const bond_price::SvenssonYieldCurve curve(
            x[0] * 0.01, x[1] * 0.01, x[2] * 0.01, x[3] * 0.01,
            x[4], x[5]);
        double result = 0.0;
        for (const Observation& observation : run.observations) {
            const double model_price = curve.price(observation.bond);
            const double model_yield =
                observation.bond.yield_from_dirty_price(model_price);
            const double residual =
                observation.observed_yield - model_yield;
            result += residual * residual;
        }
        if (record) {
            run.parameters.push_back(x);
            run.losses.push_back(result);
        }
        return result;
    } catch (const std::exception&) {
        if (record) {
            run.parameters.push_back(x);
            run.losses.push_back(1.0e100);
        }
        return 1.0e100;
    }
}

double objective(const std::vector<double>& x, std::vector<double>& gradient,
                 void* context) {
    Run& run = *static_cast<Run*>(context);
    const double value = loss(x, run);
    if (gradient.empty()) {
        return value;
    }
    for (std::size_t index = 0; index < x.size(); ++index) {
        const double step = 1.0e-5 * std::max(1.0, std::abs(x[index]));
        std::vector<double> lower = x;
        std::vector<double> upper = x;
        lower[index] -= step;
        upper[index] += step;
        const double lower_value = loss(lower, run, false);
        const double upper_value = loss(upper, run, false);
        gradient[index] = (upper_value - lower_value) / (2.0 * step);
    }
    return value;
}

void write_outputs(const std::string& path, const Run& run) {
    std::ofstream detailed(path);
    if (!detailed) {
        throw std::runtime_error("unable to open output: " + path);
    }
    const std::filesystem::path summary_path =
        std::filesystem::path(path).parent_path() /
        (std::filesystem::path(path).stem().string() + "_summary.csv");
    std::ofstream summary(summary_path);
    if (!summary) {
        throw std::runtime_error("unable to open summary: " +
                                 summary_path.string());
    }
    detailed << std::setprecision(17);
    summary << std::setprecision(17);
    detailed << "iteration,beta0,beta1,beta2,beta3,tau1,tau2,loss,isin,"
                "observed_yield,model_yield,residual,squared_error,"
                "model_dirty_price\n";
    summary << "iteration,beta0,beta1,beta2,beta3,tau1,tau2,loss\n";
    for (std::size_t iteration = 0; iteration < run.parameters.size();
         ++iteration) {
        const std::vector<double>& x = run.parameters[iteration];
        summary << iteration << ',' << x[0] << ',' << x[1] << ',' << x[2]
                << ',' << x[3] << ',' << x[4] << ',' << x[5] << ','
                << run.losses[iteration] << '\n';
        try {
            const bond_price::SvenssonYieldCurve curve(
                x[0] * 0.01, x[1] * 0.01, x[2] * 0.01, x[3] * 0.01,
                x[4], x[5]);
            for (const Observation& observation : run.observations) {
                const double price = curve.price(observation.bond);
                const double model =
                    observation.bond.yield_from_dirty_price(price);
                const double residual =
                    observation.observed_yield - model;
                detailed << iteration << ',' << x[0] << ',' << x[1] << ','
                         << x[2] << ',' << x[3] << ',' << x[4] << ',' << x[5]
                         << ',' << run.losses[iteration] << ','
                         << observation.isin << ','
                         << observation.observed_yield << ',' << model << ','
                         << residual << ',' << residual * residual << ','
                         << price << '\n';
            }
        } catch (const std::exception&) {
        }
    }
}

}  // namespace

int main(int argc, char* argv[]) {
    if (argc < 3 || argc > 6) {
        std::cerr << "Usage: " << argv[0]
                  << " <bonds-clean.csv> <output.csv> [max-evaluations]"
                     " [relative-loss-threshold] [as-of YYYY-MM-DD]\n";
        return 2;
    }
    try {
        const int max_evaluations = argc >= 4 ? std::stoi(argv[3]) : 20;
        const double threshold = argc >= 5 ? std::stod(argv[4]) : 1.0e-8;
        const Date as_of = date(argc >= 6 ? argv[5] : "2026-11-26");
        if (max_evaluations <= 0 || !std::isfinite(threshold) ||
            threshold < 0.0) {
            throw std::invalid_argument("invalid optimizer settings");
        }

        csv::Reader input(argv[1]);
        const csv::Row& header = input.header();
        const auto isin = csv::column_index(header, "ISIN");
        const auto coupon = csv::column_index(header, "COUPON");
        const auto ytm = csv::column_index(header, "YTM");
        const auto maturity_column = csv::column_index(header, "MATURITY");
        const auto issued = csv::column_index(header, "ISSUED");
        std::vector<Observation> observations;
        csv::Row row;
        while (input.next(row)) {
            const double observed = percent(row[ytm]);
            observations.push_back(
                {row[isin],
                 Bond(percent(row[coupon]), observed, as_of,
                      date(row[issued]), maturity(row[maturity_column]), 100,
                      1),
                 observed});
        }
        if (observations.empty()) {
            throw std::invalid_argument("input contains no bonds");
        }

        Run run{observations, {}, {}};
        std::vector<double> parameters = {2, 1, 0, 0, 1, 15};
        nlopt::opt optimizer(nlopt::LD_SLSQP, 6);
        optimizer.set_lower_bounds({-100, -100, -100, -100, 1.0e-6, 1.0e-6});
        optimizer.set_upper_bounds({100, 100, 100, 100, 1000, 1000});
        optimizer.set_min_objective(objective, &run);
        optimizer.set_maxeval(max_evaluations);
        optimizer.set_ftol_rel(threshold);
        double final_loss = 0.0;
        const nlopt::result result = optimizer.optimize(parameters, final_loss);
        std::cout << "NLopt result " << static_cast<int>(result)
                  << ": loss " << final_loss
                  << ", beta0 " << parameters[0] << ", beta1 "
                  << parameters[1] << ", beta2 " << parameters[2]
                  << ", beta3 " << parameters[3] << ", tau1 "
                  << parameters[4] << ", tau2 " << parameters[5] << '\n';
        write_outputs(argv[2], run);
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << '\n';
        return 1;
    }
}
