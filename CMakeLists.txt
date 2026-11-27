cmake_minimum_required(VERSION 3.16)

project(yield_curve_processor VERSION 0.1.0 LANGUAGES CXX)

find_package(NLopt CONFIG REQUIRED
    PATHS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/nlopt/install/lib/cmake/nlopt"
    NO_DEFAULT_PATH
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(yield_curve_processor
    src/main.cpp
    src/csv.cpp
    src/yield_curve_cleaner.cpp
)

add_executable(bond_price_converter
    src/bond_price_main.cpp
    src/bond.cpp
    src/bond_price_converter.cpp
    src/svensson_yield_curve.cpp
    src/csv.cpp
)

add_executable(bond_round_trip_checker
    src/bond_round_trip_main.cpp
    src/bond.cpp
    src/csv.cpp
)

add_executable(svensson_optimizer
    src/svensson_optimizer_nlopt_main.cpp
    src/bond.cpp
    src/csv.cpp
    src/svensson_yield_curve.cpp
)

target_link_libraries(svensson_optimizer PRIVATE NLopt::nlopt)

if (MSVC)
    target_compile_options(yield_curve_processor PRIVATE /W4 /permissive-)
    target_compile_options(bond_price_converter PRIVATE /W4 /permissive-)
    target_compile_options(bond_round_trip_checker PRIVATE /W4 /permissive-)
    target_compile_options(svensson_optimizer PRIVATE /W4 /permissive-)
else()
    target_compile_options(yield_curve_processor PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(bond_price_converter PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(bond_round_trip_checker PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(svensson_optimizer PRIVATE -Wall -Wextra -Wpedantic)
endif()
