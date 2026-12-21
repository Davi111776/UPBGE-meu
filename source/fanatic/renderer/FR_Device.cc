/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "FR_Device.h"

namespace fanatic::renderer {

void submit_draw_list(const SceneDrawList &list, IRenderDevice &device)
{
  device.begin_pass("Opaque");
  for (const DrawBatch &b : list.opaque) {
    device.draw_instanced(b.mesh_id, b.material_id, b.lod, static_cast<uint32_t>(b.instances.size()));
  }
  device.end_pass();
  device.begin_pass("Transparent");
  for (const DrawBatch &b : list.transparent) {
    device.draw_instanced(b.mesh_id, b.material_id, b.lod, 1);
  }
  device.end_pass();
}

}  // namespace fanatic::renderer
