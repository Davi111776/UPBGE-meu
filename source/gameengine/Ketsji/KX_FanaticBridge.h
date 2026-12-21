/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Ponte entre o loop do UPBGE e o Fanatic Runtime.
 */

class KX_Scene;
class SCA_IInputDevice;
class RAS_ICanvas;

void KX_FanaticTick(KX_Scene *scene, float dt, SCA_IInputDevice *device, RAS_ICanvas *canvas);
/** Jogo pausado: a lógica e a física não devem avançar. */
bool KX_FanaticPaused();
/** O botão "Sair" foi acionado. */
bool KX_FanaticWantsExit();
/** Desenha o HUD/menus; chamar antes de trocar os buffers. */
void KX_FanaticDraw(int width, int height);
void KX_FanaticStop();
