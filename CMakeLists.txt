cmake_minimum_required(VERSION 3.16)

project(yield_curve_processor VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(yield_curve_processor
    src/main.cpp
    src/csv.cpp
    src/yield_curve_cleaner.cpp
)

if (MSVC)
    target_compile_options(yield_curve_processor PRIVATE /W4 /permissive-)
else()
    target_compile_options(yield_curve_processor PRIVATE -Wall -Wextra -Wpedantic)
endif()
