# SPDX-License-Identifier: GPL-2.0-or-later
#
# Fanatic Physics (Módulo 3). O núcleo não depende de nenhum motor de física;
# Jolt e Bullet são backends opcionais.
#  - Bullet: usa o `extern_bullet` do UPBGE quando o alvo existe.
#  - Jolt:   -DWITH_FANATIC_PHYSICS_JOLT=ON e Jolt baixado em extern/jolt
#            (rode tools/fetch_jolt.sh). Nao testado dentro do build do UPBGE.

set(SRC
  FP_Character.cc FP_Character.h
  FP_Debug.cc FP_Debug.h
  FP_Forces.cc FP_Forces.h
  FP_Math.h
  FP_Quality.cc FP_Quality.h
  FP_Rope.cc FP_Rope.h
  FP_Soft.cc FP_Soft.h
  FP_World.cc FP_World.h
  FP_Backends.h
)

option(WITH_FANATIC_PHYSICS_BULLET "Fanatic Physics: backend Bullet (extern do UPBGE)" ON)
option(WITH_FANATIC_PHYSICS_JOLT "Fanatic Physics: backend Jolt (extern/jolt)" OFF)

add_library(bf_fanatic_physics STATIC ${SRC})
target_include_directories(bf_fanatic_physics PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(bf_fanatic_physics PUBLIC cxx_std_17)

if(WITH_FANATIC_PHYSICS_BULLET AND TARGET extern_bullet)
  target_sources(bf_fanatic_physics PRIVATE FP_BulletWorld.cc)
  target_compile_definitions(bf_fanatic_physics PUBLIC FANATIC_PHYSICS_BULLET)
  target_include_directories(bf_fanatic_physics PRIVATE ${CMAKE_SOURCE_DIR}/extern/bullet2/src)
  target_link_libraries(bf_fanatic_physics PUBLIC extern_bullet)
  # O extern_bullet do UPBGE é compilado em precisão dupla.
  target_compile_definitions(bf_fanatic_physics PRIVATE BT_USE_DOUBLE_PRECISION)
endif()

if(WITH_FANATIC_PHYSICS_JOLT)
  set(FANATIC_JOLT_DIR "${CMAKE_SOURCE_DIR}/extern/jolt" CACHE PATH "Pasta do JoltPhysics (tag v5.7.0)")
  if(EXISTS "${FANATIC_JOLT_DIR}/Build/CMakeLists.txt")
    set(TARGET_UNIT_TESTS OFF CACHE BOOL "" FORCE)
    set(TARGET_HELLO_WORLD OFF CACHE BOOL "" FORCE)
    set(TARGET_PERFORMANCE_TEST OFF CACHE BOOL "" FORCE)
    set(TARGET_SAMPLES OFF CACHE BOOL "" FORCE)
    set(TARGET_VIEWER OFF CACHE BOOL "" FORCE)
    add_subdirectory(${FANATIC_JOLT_DIR}/Build ${CMAKE_CURRENT_BINARY_DIR}/jolt)
    target_sources(bf_fanatic_physics PRIVATE FP_JoltWorld.cc)
    target_compile_definitions(bf_fanatic_physics PUBLIC FANATIC_PHYSICS_JOLT)
    target_link_libraries(bf_fanatic_physics PUBLIC Jolt)
  else()
    message(WARNING "WITH_FANATIC_PHYSICS_JOLT=ON mas ${FANATIC_JOLT_DIR} nao existe (rode tools/fetch_jolt.sh)")
  endif()
endif()
