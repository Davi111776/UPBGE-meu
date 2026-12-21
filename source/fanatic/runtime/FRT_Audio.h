/* SPDX-License-Identifier: GPL-2.0-or-later */
#pragma once

/** \file
 * Sistema de áudio 2D/3D: grupos com volume, atenuação por distância, pan,
 * prioridades, limite de vozes, eventos nomeados e flag de streaming.
 *
 * LIMITAÇÃO: a decodificação e a saída real de som ficam atrás de `IAudioBackend`.
 * Só existe `NullAudioBackend` (registra chamadas, não toca nada). Um backend real
 * (candidato: miniaudio, domínio público/MIT) ainda NÃO foi escrito.
 */

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "FRT_Math.h"

namespace fanatic::runtime {

enum class Rolloff : unsigned char { Linear, Inverse, Logarithmic };

struct SoundDesc {
  std::string name;
  std::string group = "sfx";
  float volume = 1.0f;
  float pitch = 1.0f;
  float duration = 1.0f; /* s; usado quando o backend não informa fim */
  bool loop = false;
  bool spatial = false;  /* false = 2D */
  bool stream = false;   /* áudio longo: o backend deve ler em blocos */
  float min_dist = 1.0f; /* ganho 1 até aqui */
  float max_dist = 30.0f;
  Rolloff rolloff = Rolloff::Linear;
  int priority = 50;     /* maior vence ao disputar vozes */
};

struct Listener {
  Vec3 position;
  Vec3 forward{0, 1, 0};
  Vec3 up{0, 0, 1};
};

class IAudioBackend {
 public:
  virtual ~IAudioBackend() = default;
  virtual void start_voice(int voice, const SoundDesc &s) = 0;
  virtual void update_voice(int voice, float gain, float pan, float pitch) = 0;
  virtual void stop_voice(int voice) = 0;
  virtual bool voice_finished(int /*voice*/) { return false; }
  /** true: o backend sabe quando o som acaba; `duration` é ignorada. */
  virtual bool knows_end() const { return false; }
  virtual void pause_all() {}
  virtual void resume_all() {}
};

class NullAudioBackend : public IAudioBackend {
 public:
  void start_voice(int, const SoundDesc &) override { started++; }
  void update_voice(int, float g, float p, float) override { last_gain = g; last_pan = p; }
  void stop_voice(int) override { stopped++; }
  int started = 0, stopped = 0;
  float last_gain = 0, last_pan = 0;
};

/** Ganho de atenuação por distância (0..1). */
float distance_gain(Rolloff r, float dist, float min_dist, float max_dist);

class AudioSystem {
 public:
  explicit AudioSystem(std::shared_ptr<IAudioBackend> backend = nullptr);

  /** Troca a saída de som (para as vozes atuais antes). */
  void set_backend(std::shared_ptr<IAudioBackend> backend)
  {
    if (!backend) {
      return;
    }
    stop_all();
    be_ = std::move(backend);
  }
  void stop_all()
  {
    for (const Voice &v : voices_) {
      be_->stop_voice(v.id);
    }
    voices_.clear();
  }
  void pause_all() { be_->pause_all(); }
  void resume_all() { be_->resume_all(); }

  /* Grupos: "master" existe sempre; os demais têm master como pai. */
  bool add_group(const std::string &name);
  bool set_group_volume(const std::string &group, float v);
  bool set_group_mute(const std::string &group, bool m);
  float group_volume(const std::string &group) const; /* efetivo (com master) */

  bool register_sound(const SoundDesc &s);
  bool has_sound(const std::string &n) const { return sounds_.count(n) != 0; }
  void set_max_voices(int n) { max_voices_ = n < 1 ? 1 : n; }
  int voice_count() const { return (int)voices_.size(); }

  /** Toca. Devolve id da voz (>0) ou 0 se recusado (som/grupo desconhecido, sem vaga). */
  int play(const std::string &sound, const Vec3 *position = nullptr);
  void stop(int voice, float fade = 0.0f);
  void stop_group(const std::string &group);
  bool is_playing(int voice) const;

  /* Eventos de áudio (colisão, animação, trigger, cutscene) → som. */
  void bind_event(const std::string &event, const std::string &sound);
  int on_event(const std::string &event, const Vec3 *position = nullptr);

  void set_listener(const Listener &l) { listener_ = l; }
  void update(float dt);

  /** Última pan/ganho calculados para uma voz (para testes e UI de debug). */
  bool voice_state(int voice, float &gain, float &pan) const;

  int rejected_count = 0; /* plays recusados por falta de vaga */
  int stolen_count = 0;

 private:
  struct Group {
    float volume = 1.0f;
    bool mute = false;
  };
  struct Voice {
    int id;
    SoundDesc s;
    Vec3 pos;
    bool has_pos;
    float age = 0.0f, gain = 0.0f, pan = 0.0f;
    float fade_t = 0.0f, fade_dur = 0.0f;
    bool fading_out = false;
  };
  void compute(Voice &v) const;
  std::shared_ptr<IAudioBackend> be_;
  std::map<std::string, Group> groups_;
  std::map<std::string, SoundDesc> sounds_;
  std::map<std::string, std::string> events_;
  std::vector<Voice> voices_;
  Listener listener_;
  int max_voices_ = 32, next_id_ = 1;
};

}  // namespace fanatic::runtime
