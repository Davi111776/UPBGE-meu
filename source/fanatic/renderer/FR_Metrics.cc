/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "FR_Metrics.h"

#include <algorithm>
#include <cmath>

namespace fanatic::renderer {

void FrameTimeStats::add(double frame_ms)
{
  if (!(frame_ms >= 0.0) || !std::isfinite(frame_ms)) {
    return;
  }
  if (samples_.size() < window_) {
    samples_.push_back(frame_ms);
  }
  else {
    samples_[next_] = frame_ms;
  }
  next_ = (next_ + 1) % window_;
}

namespace {
double percentile(std::vector<double> sorted, double p)
{
  /* Método "nearest rank". */
  const size_t n = sorted.size();
  size_t rank = static_cast<size_t>(std::ceil(p * static_cast<double>(n)));
  rank = std::min(std::max<size_t>(rank, 1), n);
  return sorted[rank - 1];
}
}  // namespace

FrameTimeSummary FrameTimeStats::summary() const
{
  FrameTimeSummary s;
  s.samples = samples_.size();
  if (samples_.empty()) {
    return s;
  }
  std::vector<double> sorted = samples_;
  std::sort(sorted.begin(), sorted.end());
  double sum = 0;
  for (double v : sorted) {
    sum += v;
  }
  s.avg_ms = sum / static_cast<double>(s.samples);
  s.min_ms = sorted.front();
  s.max_ms = sorted.back();
  s.p95_ms = percentile(sorted, 0.95);
  s.p99_ms = percentile(sorted, 0.99);
  s.fps_avg = s.avg_ms > 0 ? 1000.0 / s.avg_ms : 0;
  double var = 0;
  for (double v : sorted) {
    var += (v - s.avg_ms) * (v - s.avg_ms);
    if (v > 2.0 * s.avg_ms) {
      s.spikes++;
    }
  }
  s.stddev_ms = std::sqrt(var / static_cast<double>(s.samples));
  return s;
}

}  // namespace fanatic::renderer
