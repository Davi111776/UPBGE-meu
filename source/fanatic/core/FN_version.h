/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Identificação de versão da Fanatic Studio. Deve coincidir com
 * addons/fanatic_studio/version.py (verificado por tests/test_version_sync.py).
 */

#define FANATIC_VERSION_MAJOR 0
#define FANATIC_VERSION_MINOR 2
#define FANATIC_VERSION_PATCH 0

/** Versão do formato de dados do projeto (igual a PROJECT_SCHEMA_VERSION no Python). */
#define FANATIC_PROJECT_SCHEMA_VERSION 1

namespace fanatic {

/** Retorna "MAJOR.MINOR.PATCH". O ponteiro é estático e nunca nulo. */
const char *version_string();

}  // namespace fanatic
