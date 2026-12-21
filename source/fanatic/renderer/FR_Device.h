/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Interface de dispositivo gráfico do Fanatic Renderer. O resto do renderer só
 * fala com `IRenderDevice`; Vulkan, OpenGL etc. serão backends dessa interface.
 *
 * Neste módulo só existe `NullDevice` (conta chamadas, não desenha nada). O
 * protótipo Vulkan real está em prototype_vulkan/ e ainda NÃO implementa esta
 * interface: ele valida a API gráfica, não a integração.
 */

#include <cstdint>
#include <string>

#include "FR_Scene.h"

namespace fanatic::renderer {

struct FrameStats {
  uint32_t draw_calls = 0;
  uint32_t instances = 0;
  uint32_t passes = 0;
};

class IRenderDevice {
 public:
  virtual ~IRenderDevice() = default;
  virtual const char *backend_name() const = 0;
  virtual void begin_frame() = 0;
  virtual void begin_pass(const char *name) = 0;
  /** Um draw call instanciado: `instance_count` cópias da malha em `lod`. */
  virtual void draw_instanced(uint32_t mesh_id, uint32_t material_id, int lod,
                              uint32_t instance_count) = 0;
  virtual void end_pass() = 0;
  virtual void end_frame() = 0;
  virtual FrameStats last_frame_stats() const = 0;
};

class NullDevice final : public IRenderDevice {
 public:
  const char *backend_name() const override { return "null"; }
  void begin_frame() override { current_ = {}; in_frame_ = true; }
  void begin_pass(const char *) override { current_.passes++; }
  void draw_instanced(uint32_t, uint32_t, int, uint32_t n) override
  {
    current_.draw_calls++;
    current_.instances += n;
  }
  void end_pass() override {}
  void end_frame() override { last_ = current_; in_frame_ = false; }
  FrameStats last_frame_stats() const override { return last_; }

 private:
  FrameStats current_, last_;
  bool in_frame_ = false;
};

/** Traduz a lista de draw calls em chamadas ao dispositivo (opacos, depois transparentes). */
void submit_draw_list(const SceneDrawList &list, IRenderDevice &device);

}  // namespace fanatic::renderer
