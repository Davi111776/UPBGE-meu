/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Estatísticas de tempo de quadro (janela deslizante). Recebe tempos em ms de
 * quem mede (o runtime); não lê nenhum relógio nem GPU por conta própria.
 */

#include <cstddef>
#include <vector>

namespace fanatic::renderer {

struct FrameTimeSummary {
  size_t samples = 0;
  double avg_ms = 0, min_ms = 0, max_ms = 0, p95_ms = 0, p99_ms = 0;
  double fps_avg = 0;
  double stddev_ms = 0;   /* variação do tempo de quadro */
  size_t spikes = 0;      /* quadros > 2x a média */
};

class FrameTimeStats {
 public:
  explicit FrameTimeStats(size_t window = 240) : window_(window ? window : 1) {}
  void add(double frame_ms);
  FrameTimeSummary summary() const;
  void clear() { samples_.clear(); next_ = 0; }

 private:
  size_t window_;
  size_t next_ = 0;
  std::vector<double> samples_;
};

}  // namespace fanatic::renderer
