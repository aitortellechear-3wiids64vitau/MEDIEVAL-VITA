#pragma once
#include <psp2/audioout.h>
#include <psp2/kernel/threadmgr.h>
#include <atomic>
#include <cmath>
#include <cstdint>

struct VitaAudioEngine {
  static constexpr int SAMPLE_RATE = 48000;
  static constexpr int GRAIN = 1024;
  static constexpr int DELAY_LEN = 12000; // 250ms warm acoustic cathedral reverb tail

  std::atomic<bool> running{false};
  std::atomic<bool> musicEnabled{true};
  std::atomic<bool> sfxEnabled{true};
  std::atomic<int> pendingSfx{0}; // 1=place, 2=demolish, 3=rotate/ui, 4=city_fanfare, 5=hoof, 6=water

  SceUID threadId = -1;
  int port = -1;

  // Synth voices (accessed only on audio thread)
  struct Voice {
    float freq = 0.0f;
    float phase = 0.0f;
    float env = 0.0f;
    float decay = 0.9995f;
    float bright = 0.5f;
    int type = 0; // 0=lute harp, 1=wooden flute, 2=drone
  };

  static constexpr int MAX_VOICES = 10;
  Voice voices[MAX_VOICES]{};
  float delayBuf[DELAY_LEN]{};
  int delayIdx = 0;
  int sfxNoiseTimer = 0;
  float sfxEnv = 0.0f;
  float sfxFreq = 180.0f;
  uint32_t rng = 1234567U;
  uint64_t sampleCounter = 0;
  int stepCounter = 0;

  static int audioThreadEntry(SceSize args, void* argp) {
    (void)args;
    auto* self = *static_cast<VitaAudioEngine**>(argp);
    self->runLoop();
    return 0;
  }

  void start() {
    if (running.load()) return;
    port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, GRAIN, SAMPLE_RATE,
                               SCE_AUDIO_OUT_PARAM_FORMAT_S16_STEREO);
    if (port < 0) return;
    running.store(true);
    VitaAudioEngine* selfPtr = this;
    threadId = sceKernelCreateThread("ReinoAudioThread", audioThreadEntry, 0x10000100, 0x10000, 0, 0, nullptr);
    if (threadId >= 0) {
      sceKernelStartThread(threadId, sizeof(selfPtr), &selfPtr);
    } else {
      running.store(false);
    }
  }

  void stop() {
    if (!running.load()) return;
    running.store(false);
    if (threadId >= 0) {
      sceKernelWaitThreadEnd(threadId, nullptr, nullptr);
      sceKernelDeleteThread(threadId);
      threadId = -1;
    }
    if (port >= 0) {
      sceAudioOutReleasePort(port);
      port = -1;
    }
  }

  void triggerSfx(int id) {
    if (!sfxEnabled.load()) return;
    pendingSfx.store(id);
  }

private:
  inline float nextRand() {
    rng = rng * 1664525U + 1013904223U;
    return ((rng >> 16) / 65535.0f) * 2.0f - 1.0f;
  }

  void spawnVoice(float freq, float amp, float decay, int type) {
    int best = 0;
    float minE = 999.0f;
    for (int i = 0; i < MAX_VOICES; ++i) {
      if (voices[i].env < minE) {
        minE = voices[i].env;
        best = i;
      }
    }
    voices[best].freq = freq;
    voices[best].phase = 0.0f;
    voices[best].env = amp;
    voices[best].decay = decay;
    voices[best].type = type;
  }

  void handleSfx(int id) {
    if (id == 1) { // Place stone/wood building thud + warm chime
      spawnVoice(146.83f, 0.45f, 0.9990f, 0);
      spawnVoice(293.66f, 0.30f, 0.9992f, 0);
      sfxNoiseTimer = 900;
      sfxEnv = 0.35f;
      sfxFreq = 190.0f;
    } else if (id == 2) { // Demolish crumble
      sfxNoiseTimer = 3600;
      sfxEnv = 0.42f;
      sfxFreq = 110.0f;
      spawnVoice(110.0f, 0.38f, 0.9985f, 0);
    } else if (id == 3) { // Rotate / UI click
      spawnVoice(587.33f, 0.22f, 0.9980f, 0);
    } else if (id == 4) { // Founded New City Royal Horn Fanfare (D-A-D5 chord)
      spawnVoice(293.66f, 0.32f, 0.9997f, 1);
      spawnVoice(440.00f, 0.30f, 0.9997f, 1);
      spawnVoice(587.33f, 0.28f, 0.9998f, 1);
    } else if (id == 5) { // Horse hoof clip-clop
      sfxNoiseTimer = 420;
      sfxEnv = 0.22f;
      sfxFreq = 320.0f;
    } else if (id == 6) { // Water splash
      sfxNoiseTimer = 1800;
      sfxEnv = 0.24f;
      sfxFreq = 440.0f;
    }
  }

  void stepAmbientSequencer() {
    // D Dorian medieval scale: D3, E3, F3, G3, A3, B3, C4, D4, E4, F4, G4, A4
    static constexpr float kDorian[12] = {
      146.83f, 164.81f, 174.61f, 196.00f, 220.00f, 246.94f,
      261.63f, 293.66f, 329.63f, 349.23f, 392.00f, 440.00f
    };
    static constexpr int kLutePattern[16] = {0, 4, 7, -1, 5, 4, 2, -1, 0, 3, 7, 8, 7, 4, 2, -1};
    static constexpr int kFluteNotes[8]  = {7, 9, 11, 10, 9, 7, 6, 4};

    int idx = stepCounter & 15;
    if ((stepCounter % 16) == 0) {
      // Soft open fifth drone (D3 + A3)
      spawnVoice(146.83f, 0.14f, 0.99993f, 2);
      spawnVoice(220.00f, 0.10f, 0.99993f, 2);
    }
    int n = kLutePattern[idx];
    if (n >= 0) {
      // Gentle variation every 2 bars so it never feels mechanical
      if (((stepCounter >> 4) & 3) == 2 && n > 0) n = (n + 2) % 10;
      spawnVoice(kDorian[n], 0.18f, 0.99955f, 0);
    }
    if ((stepCounter % 6) == 3) {
      int fn = kFluteNotes[(stepCounter / 6) % 8];
      spawnVoice(kDorian[fn], 0.12f, 0.99972f, 1);
    }
    ++stepCounter;
  }

  void runLoop() {
    int16_t pcm[GRAIN * 2];
    constexpr int samplesPerStep = SAMPLE_RATE / 3; // ~180 BPM gentle eighth-pulse ambient pacing

    while (running.load()) {
      int sfx = pendingSfx.exchange(0);
      if (sfx > 0) handleSfx(sfx);

      bool musOn = musicEnabled.load();
      for (int i = 0; i < GRAIN; ++i) {
        if (musOn && (sampleCounter % samplesPerStep) == 0) {
          stepAmbientSequencer();
        }
        ++sampleCounter;

        float dry = 0.0f;
        for (int v = 0; v < MAX_VOICES; ++v) {
          if (voices[v].env < 0.0005f) continue;
          voices[v].phase += (voices[v].freq * 6.2831853f) / (float)SAMPLE_RATE;
          if (voices[v].phase > 6.2831853f) voices[v].phase -= 6.2831853f;
          float ph = voices[v].phase;
          float s = 0.0f;
          if (voices[v].type == 0) { // Plucked acoustic lute (fundamental + warm 2nd + soft 3rd)
            s = std::sin(ph) * 0.68f + std::sin(ph * 2.0f) * 0.24f + std::sin(ph * 3.0f) * 0.08f;
          } else if (voices[v].type == 1) { // Breath flute / recorder
            s = std::sin(ph) * 0.85f + std::sin(ph * 2.0f) * 0.12f + nextRand() * 0.03f;
          } else { // Soft ambient string drone
            s = std::sin(ph) * 0.78f + std::sin(ph * 1.5f) * 0.12f + std::sin(ph * 2.0f) * 0.10f;
          }
          dry += s * voices[v].env;
          voices[v].env *= voices[v].decay;
        }

        // Procedural SFX transient layer
        if (sfxNoiseTimer > 0) {
          dry += nextRand() * sfxEnv * 0.55f;
          sfxEnv *= 0.997f;
          --sfxNoiseTimer;
        }

        // Warm acoustic hall reverb delay
        float delayed = delayBuf[delayIdx];
        delayBuf[delayIdx] = dry * 0.45f + delayed * 0.38f;
        delayIdx = (delayIdx + 1) % DELAY_LEN;

        float mixL = (dry + delayed * 0.52f) * 0.65f;
        float mixR = (dry + delayBuf[(delayIdx + DELAY_LEN / 2) % DELAY_LEN] * 0.52f) * 0.65f;

        auto clampPCM = [](float f) -> int16_t {
          if (f > 0.98f) f = 0.98f;
          if (f < -0.98f) f = -0.98f;
          return (int16_t)(f * 32000.0f);
        };
        pcm[i * 2]     = clampPCM(mixL);
        pcm[i * 2 + 1] = clampPCM(mixR);
      }

      sceAudioOutOutput(port, pcm);
    }
  }
};
