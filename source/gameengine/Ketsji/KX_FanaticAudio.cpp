/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "KX_FanaticAudio.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>

static std::map<std::string, std::string> g_files;

void KX_FanaticSoundFile(const std::string &name, const std::string &path)
{
  g_files[name] = path;
}

#ifdef WITH_AUDASPACE

#  include <AUD_Device.h>
#  include <AUD_Handle.h>
#  include <AUD_Sound.h>

namespace {

class AudaspaceBackend : public fanatic::runtime::IAudioBackend {
 public:
  ~AudaspaceBackend() override
  {
    for (auto &v : voices_) {
      AUD_Handle_stop(v.second);
      AUD_Handle_free(v.second);
    }
  }

  void start_voice(int voice, const fanatic::runtime::SoundDesc &s) override
  {
    const auto file = g_files.find(s.name);
    AUD_Device *device = file == g_files.end() ? nullptr : AUD_Device_getCurrent();
    if (!device) {
      return;
    }
    AUD_Sound *sound = AUD_Sound_file(file->second.c_str());
    AUD_Handle *handle = sound ? AUD_Device_play(device, sound, false) : nullptr;
    if (sound) {
      AUD_Sound_free(sound);
    }
    AUD_Device_free(device);
    if (!handle) {
      std::printf("[Fanatic] nao foi possivel tocar: %s\n", file->second.c_str());
      return;
    }
    /* Volume e pan vêm do Fanatic; o Audaspace não atenua por distância. */
    AUD_Handle_setRelative(handle, true);
    AUD_Handle_setAttenuation(handle, 0.0f);
    if (s.loop) {
      AUD_Handle_setLoopCount(handle, -1);
    }
    voices_[voice] = handle;
  }

  void update_voice(int voice, float gain, float pan, float pitch) override
  {
    const auto it = voices_.find(voice);
    if (it == voices_.end()) {
      return;
    }
    AUD_Handle_setVolume(it->second, gain);
    AUD_Handle_setPitch(it->second, pitch);
    /* Pan só tem efeito em arquivos mono. */
    const float location[3] = {pan, 0.0f, -std::sqrt(std::max(0.0f, 1.0f - pan * pan))};
    AUD_Handle_setLocation(it->second, location);
  }

  void stop_voice(int voice) override
  {
    const auto it = voices_.find(voice);
    if (it != voices_.end()) {
      AUD_Handle_stop(it->second);
      AUD_Handle_free(it->second);
      voices_.erase(it);
    }
  }

  bool knows_end() const override { return true; }

  /* Sem handle = falhou ao abrir: libera a voz. */
  bool voice_finished(int voice) override
  {
    const auto it = voices_.find(voice);
    return it == voices_.end() || AUD_Handle_getStatus(it->second) == AUD_STATUS_INVALID ||
           AUD_Handle_getStatus(it->second) == AUD_STATUS_STOPPED;
  }

  void pause_all() override
  {
    for (auto &v : voices_) {
      AUD_Handle_pause(v.second);
    }
  }

  void resume_all() override
  {
    for (auto &v : voices_) {
      AUD_Handle_resume(v.second);
    }
  }

 private:
  std::map<int, AUD_Handle *> voices_;
};

}  // namespace

std::shared_ptr<fanatic::runtime::IAudioBackend> KX_FanaticCreateAudio()
{
  return std::make_shared<AudaspaceBackend>();
}

#else

std::shared_ptr<fanatic::runtime::IAudioBackend> KX_FanaticCreateAudio()
{
  std::printf("[Fanatic] compilado sem Audaspace: sem som\n");
  return nullptr;
}

#endif
