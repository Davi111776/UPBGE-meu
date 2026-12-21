# SPDX-License-Identifier: GPL-2.0-or-later
#
# Fanatic Studio - código nativo próprio.
# Subdiretórios com CMakeLists.txt já fazem parte do build; os demais
# (editor) ainda só tem README com o contrato
# planejado e serão ativados nos módulos correspondentes.

add_subdirectory(core)
add_subdirectory(renderer)
add_subdirectory(physics)
add_subdirectory(runtime)
add_subdirectory(ui)
add_subdirectory(assets)
add_subdirectory(save)
