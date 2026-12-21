# SPDX-License-Identifier: GPL-2.0-or-later
#
# Fanatic Save System (Módulo 9).
#  - bf_fanatic_save:      formato, slots, autosave, estados, checkpoints, preferências (só C++17).
#  - bf_fanatic_save_glue: liga o anterior ao Fanatic Runtime e à Fanatic UI.

set(SRC
  FS_Game.cc FS_Game.h
  FS_Save.cc FS_Save.h
  FS_Value.cc FS_Value.h
)
add_library(bf_fanatic_save STATIC ${SRC})
target_include_directories(bf_fanatic_save PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(bf_fanatic_save PUBLIC cxx_std_17)

add_library(bf_fanatic_save_glue STATIC FS_Glue.cc FS_Glue.h)
target_link_libraries(bf_fanatic_save_glue PUBLIC bf_fanatic_save bf_fanatic_runtime bf_fanatic_ui)
