set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})

project(omi_rf_test)

enable_language(C ASM)

target_sources(app PRIVATE
    src/main.c
    src/rf_test.c
)
