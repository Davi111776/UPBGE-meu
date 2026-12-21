# SPDX-License-Identifier: GPL-2.0-or-later
#
# Fanatic Runtime (Módulo 4). Só C++17 + threads; não depende do editor, do
# renderer nem da física (cenas/triggers recebem posições simples).

set(SRC
  FRT_Audio.cc FRT_Audio.h
  FRT_Camera.cc FRT_Camera.h
  FRT_Cutscene.cc FRT_Cutscene.h
  FRT_Input.cc FRT_Input.h
  FRT_Math.h
  FRT_Runtime.cc FRT_Runtime.h
  FRT_Scene.cc FRT_Scene.h
)

find_package(Threads REQUIRED)
add_library(bf_fanatic_runtime STATIC ${SRC})
target_include_directories(bf_fanatic_runtime PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(bf_fanatic_runtime PUBLIC cxx_std_17)
target_link_libraries(bf_fanatic_runtime PUBLIC Threads::Threads)
