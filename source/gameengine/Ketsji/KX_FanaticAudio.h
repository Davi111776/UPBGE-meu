/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Saída de som do Fanatic pelo Audaspace (o mesmo motor de áudio do UPBGE).
 */

#include <memory>
#include <string>

#include "FRT_Audio.h"

/** nullptr se o UPBGE foi compilado sem Audaspace. */
std::shared_ptr<fanatic::runtime::IAudioBackend> KX_FanaticCreateAudio();
/** Associa o nome de um som ao arquivo (caminho absoluto, UTF-8). */
void KX_FanaticSoundFile(const std::string &name, const std::string &path);
