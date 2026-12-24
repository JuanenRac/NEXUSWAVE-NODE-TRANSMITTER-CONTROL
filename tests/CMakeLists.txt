# NEXUSWAVE-NODE-TRANSMITTER-CONTROL host tests: the hardware-independent core, built with any C++17 compiler.
# Copyright (C) 2026 JuanenRac (Electro Hobby 3D) <electrohobby3d@gmail.com>. GPL-3.0-or-later.
cmake_minimum_required(VERSION 3.16)
project(nexuswave_node_transmitter_control_host_tests CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_compile_options(-Wall -Wextra -Wpedantic -Werror)

add_executable(test_core test_core.cpp)

enable_testing()
add_test(NAME core COMMAND test_core)

add_executable(test_sequence test_sequence.cpp)
target_compile_definitions(test_sequence PRIVATE NEXUSWAVE_CONFIG_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../config")
add_test(NAME sequence COMMAND test_sequence)

add_executable(test_commands test_commands.cpp)
add_test(NAME commands COMMAND test_commands)

add_executable(test_limits test_limits.cpp)
add_test(NAME limits COMMAND test_limits)

add_executable(test_transmitter test_transmitter.cpp)
target_compile_definitions(test_transmitter PRIVATE NEXUSWAVE_CONFIG_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../config")
add_test(NAME transmitter COMMAND test_transmitter)

# The common base (copied from NEXUSWAVE-FIRMWARE, see firmware_base.lock) on a simulated node.
add_executable(test_basics test_basics.cpp)
target_include_directories(test_basics PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../core/base")
add_test(NAME basics COMMAND test_basics)

# What the node answers over the MQTT link while the chip has no path to a transmitter.
add_executable(test_link_app test_link_app.cpp)
add_test(NAME link_app COMMAND test_link_app)

# The simulated readings, the limits of config/readings.conf and the alarms.
add_executable(test_readings test_readings.cpp)
target_compile_definitions(test_readings PRIVATE NEXUSWAVE_CONFIG_DIR="${CMAKE_CURRENT_SOURCE_DIR}/../config")
add_test(NAME readings COMMAND test_readings)
