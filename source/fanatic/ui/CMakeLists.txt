# SPDX-License-Identifier: GPL-2.0-or-later
#
# Fanatic UI (Módulo 5): widgets, HUD, menus e bindings. Gera uma lista de
# desenho (DrawCmd); NÃO desenha. Depende só do Fanatic Runtime.

set(SRC
  FUI_Layout.cc
  FUI_Presets.cc FUI_Presets.h
  FUI_Settings.cc FUI_Settings.h
  FUI_UI.cc FUI_UI.h
)

add_library(bf_fanatic_ui STATIC ${SRC})
target_include_directories(bf_fanatic_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(bf_fanatic_ui PUBLIC cxx_std_17)
target_link_libraries(bf_fanatic_ui PUBLIC bf_fanatic_runtime)
