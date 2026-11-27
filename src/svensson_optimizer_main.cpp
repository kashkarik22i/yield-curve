#include "bond.hpp"
#include "csv.hpp"
#include "svensson_yield_curve.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using bond_price::Bond;
using bond_price::Date;

struct Settings {
    double beta0 = 2.0;
    double beta1 = 1.0;
    double beta2 = 0.0;
    double beta3 = 0.0;
    double tau1 = 1.0;
    double tau2 = 15.0;
    int max_iterations = 20;
    double relative_loss_threshold = 1.0e-8;
};

struct Observation {
    std::string isin;
    Bond bond;
    double observed_yield;
};

struct Parameters {
    double beta0;
    double beta1;
    double beta2;
    double beta3;
    double log_tau1;
    double log_tau2;
};

struct Evaluation {
    double loss;
    std::vector<double> model_yields;
    std::vector<double> model_prices;
};

double& component(Parameters& parameters, int dimension) {
    switch (dimension) {
    case 0:
        return parameters.beta0;
    case 1:
        return parameters.beta1;
    case 2:
        return parameters.beta2;
    case 3:
        return parameters.beta3;
    case 4:
        return parameters.log_tau1;
    default:
        return parameters.log_tau2;
    }
}

double component_value(const Parameters& parameters, int dimension) {
    switch (dimension) {
    case 0:
        return parameters.beta0;
    case 1:
        return parameters.beta1;
    case 2:
        return parameters.beta2;
    case 3:
        return parameters.beta3;
    case 4:
        return parameters.log_tau1;
    default:
        return parameters.log_tau2;
    }
}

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

Parameters initial_parameters(const Settings& settings) {
    return {settings.beta0, settings.beta1, settings.beta2, settings.beta3,
            std::log(settings.tau1), std::log(settings.tau2)};
}

bond_price::SvenssonYieldCurve curve_from(const Parameters& parameters) {
    constexpr double percentage = 0.01;
    return {parameters.beta0 * percentage, parameters.beta1 * percentage,
            parameters.beta2 * percentage, parameters.beta3 * percentage,
            std::exp(parameters.log_tau1), std::exp(parameters.log_tau2)};
}

Evaluation evaluate(const Parameters& parameters,
                    const std::vector<Observation>& observations) {
    try {
        const bond_price::SvenssonYieldCurve curve =
            curve_from(parameters);
        Evaluation result{0.0, {}, {}};
        result.model_yields.reserve(observations.size());
        result.model_prices.reserve(observations.size());
        for (const Observation& observation : observations) {
            const double model_price = curve.price(observation.bond);
            const double model_yield =
                observation.bond.yield_from_dirty_price(model_price);
            const double residual =
                observation.observed_yield - model_yield;
            result.loss += residual * residual;
            result.model_prices.push_back(model_price);
            result.model_yields.push_back(model_yield);
        }
        return result;
    } catch (const std::exception&) {
        const double not_a_number = std::numeric_limits<double>::quiet_NaN();
        return {std::numeric_limits<double>::infinity(),
                std::vector<double>(observations.size(), not_a_number),
                std::vector<double>(observations.size(), not_a_number)};
    }
}

void write_iteration(std::ofstream& output, int iteration,
                     const Parameters& parameters, const Evaluation& evaluation,
                     const std::vector<Observation>& observations) {
    const double tau1 = std::exp(parameters.log_tau1);
    const double tau2 = std::exp(parameters.log_tau2);
    for (std::size_t index = 0; index < observations.size(); ++index) {
        const double residual =
            observations[index].observed_yield -
            evaluation.model_yields[index];
        output << iteration << ',' << parameters.beta0 << ','
               << parameters.beta1 << ',' << parameters.beta2 << ','
               << parameters.beta3 << ',' << tau1 << ',' << tau2 << ','
               << evaluation.loss << ',' << observations[index].isin << ','
               << observations[index].observed_yield << ','
               << evaluation.model_yields[index] << ',' << residual << ','
               << residual * residual << ',' << evaluation.model_prices[index]
               << '\n';
    }
}

bool less_evaluation(const std::pair<Parameters, Evaluation>& left,
                     const std::pair<Parameters, Evaluation>& right) {
    return left.second.loss < right.second.loss;
}

}  // namespace

int main(int argc, char* argv[]) {
    if (argc < 3 || argc > 6) {
        std::cerr << "Usage: " << argv[0]
                  << " <bonds-clean.csv> <optimization-output.csv>"
                     " [max-iterations] [relative-loss-threshold]"
                     " [as-of YYYY-MM-DD]\n";
        return 2;
    }

    try {
        Settings settings;
        if (argc >= 4) {
            settings.max_iterations = std::stoi(argv[3]);
        }
        if (argc >= 5) {
            settings.relative_loss_threshold = std::stod(argv[4]);
        }
        const Date as_of = parse_date(argc >= 6 ? argv[5] : "2026-11-26");
        if (settings.max_iterations <= 0 ||
            !std::isfinite(settings.relative_loss_threshold) ||
            settings.relative_loss_threshold < 0.0) {
            throw std::invalid_argument(
                "iterations must be positive and threshold non-negative");
        }

        csv::Reader input(argv[1]);
        const csv::Row& header = input.header();
        const std::size_t isin_column = csv::column_index(header, "ISIN");
        const std::size_t coupon_column =
            csv::column_index(header, "COUPON");
        const std::size_t ytm_column = csv::column_index(header, "YTM");
        const std::size_t maturity_column =
            csv::column_index(header, "MATURITY");
        const std::size_t issued_column = csv::column_index(header, "ISSUED");

        std::vector<Observation> observations;
        csv::Row row;
        while (input.next(row)) {
            const double observed_yield = parse_percent(row[ytm_column]);
            observations.push_back(
                {row[isin_column],
                 Bond(parse_percent(row[coupon_column]), observed_yield, as_of,
                      parse_date(row[issued_column]),
                      parse_maturity(row[maturity_column]), 100.0, 1),
                 observed_yield});
        }
        if (observations.empty()) {
            throw std::invalid_argument("input contains no bonds");
        }

        std::ofstream output(argv[2]);
        if (!output) {
            throw std::runtime_error("unable to open output: " +
                                     std::string(argv[2]));
        }
        const std::filesystem::path detailed_path(argv[2]);
        const std::filesystem::path summary_path =
            detailed_path.parent_path() /
            (detailed_path.stem().string() + "_summary.csv");
        std::ofstream summary(summary_path);
        if (!summary) {
            throw std::runtime_error("unable to open summary output: " +
                                     summary_path.string());
        }
        output << "iteration,beta0,beta1,beta2,beta3,tau1,tau2,loss,isin,"
                  "observed_yield,model_yield,residual,squared_error,"
                  "model_dirty_price\n";
        output << std::setprecision(17);
        summary << "iteration,beta0,beta1,beta2,beta3,tau1,tau2,loss\n";
        summary << std::setprecision(17);

        const Parameters initial = initial_parameters(settings);
        std::vector<std::pair<Parameters, Evaluation>> simplex;
        simplex.push_back({initial, evaluate(initial, observations)});
        const double steps[] = {0.1, 0.1, 0.1, 0.1, 0.1, 0.1};
        for (int dimension = 0; dimension < 6; ++dimension) {
            Parameters candidate = initial;
            component(candidate, dimension) += steps[dimension];
            simplex.push_back({candidate, evaluate(candidate, observations)});
        }

        const auto report = [&](int iteration) {
            std::sort(simplex.begin(), simplex.end(), less_evaluation);
            write_iteration(output, iteration, simplex.front().first,
                            simplex.front().second, observations);
            const Parameters& parameters = simplex.front().first;
            summary << iteration << ',' << parameters.beta0 << ','
                    << parameters.beta1 << ',' << parameters.beta2 << ','
                    << parameters.beta3 << ',' << std::exp(parameters.log_tau1)
                    << ',' << std::exp(parameters.log_tau2) << ','
                    << simplex.front().second.loss << '\n';
            std::cout << "iteration " << iteration << ": loss "
                      << simplex.front().second.loss << ", beta0 "
                      << simplex.front().first.beta0 << ", beta1 "
                      << simplex.front().first.beta1 << ", beta2 "
                      << simplex.front().first.beta2 << ", beta3 "
                      << simplex.front().first.beta3 << ", tau1 "
                      << std::exp(simplex.front().first.log_tau1)
                      << ", tau2 "
                      << std::exp(simplex.front().first.log_tau2) << '\n';
        };

        report(0);
        double previous_loss = simplex.front().second.loss;
        int stagnant_iterations = 0;
        for (int iteration = 1; iteration <= settings.max_iterations;
             ++iteration) {
            std::sort(simplex.begin(), simplex.end(), less_evaluation);
            Parameters centroid{};
            for (int dimension = 0; dimension < 6; ++dimension) {
                for (int vertex = 0; vertex < 6; ++vertex) {
                    component(centroid, dimension) +=
                        component(simplex[vertex].first, dimension);
                }
            }
            centroid.beta0 /= 6.0;
            centroid.beta1 /= 6.0;
            centroid.beta2 /= 6.0;
            centroid.beta3 /= 6.0;
            centroid.log_tau1 /= 6.0;
            centroid.log_tau2 /= 6.0;

            Parameters reflected = centroid;
            reflected.beta0 += centroid.beta0 - simplex.back().first.beta0;
            reflected.beta1 += centroid.beta1 - simplex.back().first.beta1;
            reflected.beta2 += centroid.beta2 - simplex.back().first.beta2;
            reflected.beta3 += centroid.beta3 - simplex.back().first.beta3;
            reflected.log_tau1 += centroid.log_tau1 - simplex.back().first.log_tau1;
            reflected.log_tau2 += centroid.log_tau2 - simplex.back().first.log_tau2;
            const auto reflected_evaluation = evaluate(reflected, observations);

            if (reflected_evaluation.loss < simplex.front().second.loss) {
                Parameters expanded = centroid;
                expanded.beta0 += 2.0 * (reflected.beta0 - centroid.beta0);
                expanded.beta1 += 2.0 * (reflected.beta1 - centroid.beta1);
                expanded.beta2 += 2.0 * (reflected.beta2 - centroid.beta2);
                expanded.beta3 += 2.0 * (reflected.beta3 - centroid.beta3);
                expanded.log_tau1 += 2.0 * (reflected.log_tau1 - centroid.log_tau1);
                expanded.log_tau2 += 2.0 * (reflected.log_tau2 - centroid.log_tau2);
                const auto expanded_evaluation = evaluate(expanded, observations);
                simplex.back() = expanded_evaluation.loss < reflected_evaluation.loss
                                     ? std::make_pair(expanded, expanded_evaluation)
                                     : std::make_pair(reflected, reflected_evaluation);
            } else if (reflected_evaluation.loss < simplex[5].second.loss) {
                simplex.back() = {reflected, reflected_evaluation};
            } else {
                Parameters contracted = centroid;
                contracted.beta0 += 0.5 * (simplex.back().first.beta0 - centroid.beta0);
                contracted.beta1 += 0.5 * (simplex.back().first.beta1 - centroid.beta1);
                contracted.beta2 += 0.5 * (simplex.back().first.beta2 - centroid.beta2);
                contracted.beta3 += 0.5 * (simplex.back().first.beta3 - centroid.beta3);
                contracted.log_tau1 += 0.5 * (simplex.back().first.log_tau1 - centroid.log_tau1);
                contracted.log_tau2 += 0.5 * (simplex.back().first.log_tau2 - centroid.log_tau2);
                const auto contracted_evaluation = evaluate(contracted, observations);
                if (contracted_evaluation.loss < simplex.back().second.loss) {
                    simplex.back() = {contracted, contracted_evaluation};
                } else {
                    for (int vertex = 1; vertex < 7; ++vertex) {
                        Parameters shrunk = simplex.front().first;
                        shrunk.beta0 += 0.5 * (simplex[vertex].first.beta0 - shrunk.beta0);
                        shrunk.beta1 += 0.5 * (simplex[vertex].first.beta1 - shrunk.beta1);
                        shrunk.beta2 += 0.5 * (simplex[vertex].first.beta2 - shrunk.beta2);
                        shrunk.beta3 += 0.5 * (simplex[vertex].first.beta3 - shrunk.beta3);
                        shrunk.log_tau1 += 0.5 * (simplex[vertex].first.log_tau1 - shrunk.log_tau1);
                        shrunk.log_tau2 += 0.5 * (simplex[vertex].first.log_tau2 - shrunk.log_tau2);
                        simplex[vertex] = {shrunk, evaluate(shrunk, observations)};
                    }
                }
            }

            report(iteration);
            const double loss = simplex.front().second.loss;
            const double relative_change =
                std::abs(previous_loss - loss) /
                std::max(1.0, std::abs(previous_loss));
            previous_loss = loss;
            if (relative_change <= settings.relative_loss_threshold) {
                ++stagnant_iterations;
            } else {
                stagnant_iterations = 0;
            }
            double simplex_spread = 0.0;
            for (const auto& vertex : simplex) {
                for (int dimension = 0; dimension < 6; ++dimension) {
                    simplex_spread = std::max(
                        simplex_spread,
                        std::abs(component_value(vertex.first, dimension) -
                                 component_value(simplex.front().first,
                                                 dimension)));
                }
            }
            if (settings.relative_loss_threshold > 0.0 &&
                stagnant_iterations >= 3 &&
                simplex_spread <= settings.relative_loss_threshold) {
                break;
            }
        }
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << '\n';
        return 1;
    }
}
