# SPDX-License-Identifier: GPL-2.0-or-later
#
# Fanatic Assets (Módulo 6): registro, dependências, duplicados, planejamento de
# formatos de textura. C++17 puro, sem dependências.

set(SRC FA_Assets.cc FA_Assets.h)

add_library(bf_fanatic_assets STATIC ${SRC})
target_include_directories(bf_fanatic_assets PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(bf_fanatic_assets PUBLIC cxx_std_17)
