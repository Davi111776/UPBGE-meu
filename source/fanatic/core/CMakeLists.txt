# SPDX-License-Identifier: GPL-2.0-or-later

set(SRC
  FN_version.cc
  FN_version.h
)

add_library(bf_fanatic_core STATIC ${SRC})
target_include_directories(bf_fanatic_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
