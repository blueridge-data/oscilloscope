# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 3.20.0)
set(BOARD nucleo_g474re)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(oscilloscope)

target_sources(app PRIVATE
    src/main.c
    src/board_init.c
    src/scope_sampler.c
    src/scope_trace.c
    src/scope_ui.c
)
