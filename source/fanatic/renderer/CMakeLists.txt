# SPDX-License-Identifier: GPL-2.0-or-later
#
# Fanatic Renderer (Módulo 2): núcleo independente de API gráfica, sem
# dependências externas. O protótipo Vulkan é separado (prototype_vulkan/).

set(SRC
  FR_Device.cc
  FR_Device.h
  FR_Effects.cc
  FR_Effects.h
  FR_Lighting.cc
  FR_Lighting.h
  FR_Material.cc
  FR_Material.h
  FR_Math.cc
  FR_Math.h
  FR_Metrics.cc
  FR_Metrics.h
  FR_Particles.cc
  FR_Particles.h
  FR_Quality.cc
  FR_Quality.h
  FR_Scene.cc
  FR_Scene.h
  FR_Water.cc
  FR_Water.h
)

add_library(bf_fanatic_renderer STATIC ${SRC})
target_include_directories(bf_fanatic_renderer PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(bf_fanatic_renderer PUBLIC cxx_std_17)
