#pragma once
#include <atomic>
#include <cmath>
#include <cstdint>
#include <algorithm>

// Clean, click-free, warm acoustic D-Dorian medieval synthesizer + procedural SFX
// Sample-rate independent (48000 Hz on Vita/WiiU, 22050 Hz on 3DS)
struct AudioSynthCore {
  static constexpr int MAX_VOICES = 16;
  static constexpr int DELAY_LEN  = 9600; // ~200ms @ 48kHz acoustic hall tail

  struct Voice {
    float freq = 0.0f;
    float phase = 0.0f;
    float env = 0.0f;
    float targetAmp = 0.0f;
    float decay = 0.9995f;
    float lpfState = 0.0f;
    float vibPhase = 0.0f;
    int attackLeft = 0;
    int attackTotal = 1;
    int type = 0; // 0=acoustic lute, 1=wooden flute, 2=warm drone, 3=percussion thud
    float pitchSlide = 1.0f;
  };

  Voice voices[MAX_VOICES]{};
  float delayL[DELAY_LEN]{};
  float delayR[DELAY_LEN]{};
  int delayIdx = 0;
  int sampleRate = 48000;
  uint64_t sampleCounter = 0;
  int stepCounter = 0;
  uint32_t rng = 987654321U;

  std::atomic<bool> musicEnabled{true};
  std::atomic<bool> sfxEnabled{true};
  std::atomic<int> pendingSfx{0}; // 1=place, 2=demolish, 3=ui, 4=city_fanfare, 5=hoof, 6=water

  void init(int rateHz) {
    sampleRate = std::max(8000, rateHz);
    for (int i = 0; i < MAX_VOICES; ++i) voices[i] = Voice{};
    for (int i = 0; i < DELAY_LEN; ++i) { delayL[i] = 0.0f; delayR[i] = 0.0f; }
    delayIdx = 0;
    sampleCounter = 0;
    stepCounter = 0;
  }

  void triggerSfx(int id) {
    if (sfxEnabled.load()) pendingSfx.store(id);
  }

  inline float nextRand() {
    rng = rng * 1664525U + 1013904223U;
    return ((rng >> 16) / 65535.0f) * 2.0f - 1.0f;
  }

  void spawnVoice(float freq, float amp, float decaySec, int type, float attackMs = 9.0f, float slide = 1.0f) {
    int best = -1;
    float minLvl = 1e9f;
    for (int i = 0; i < MAX_VOICES; ++i) {
      float lvl = voices[i].env + (voices[i].attackLeft > 0 ? voices[i].targetAmp : 0.0f);
      if (lvl < 0.0005f) { best = i; break; }
      if (lvl < minLvl) { minLvl = lvl; best = i; }
    }
    if (best < 0) best = 0;

    Voice& v = voices[best];
    v.freq = freq;
    v.phase = 0.0f;
    v.lpfState = 0.0f;
    v.vibPhase = 0.0f;
    v.env = 0.0f;
    v.targetAmp = amp;
    v.attackTotal = std::max(1, (int)((attackMs * 0.001f) * (float)sampleRate));
    v.attackLeft = v.attackTotal;
    // Decay coefficient per sample: reach -60dB (0.001) after decaySec
    v.decay = std::pow(0.001f, 1.0f / std::max(100.0f, decaySec * (float)sampleRate));
    v.type = type;
    v.pitchSlide = slide;
  }

  void handleSfx(int id) {
    if (id == 1) { // Place: warm woody thump + soft lute fifth
      spawnVoice(145.0f, 0.24f, 0.14f, 3, 2.0f, 0.9994f);
      spawnVoice(293.66f, 0.16f, 0.32f, 0, 5.0f, 1.0f);
    } else if (id == 2) { // Demolish: deep stone thud
      spawnVoice(98.0f, 0.28f, 0.24f, 3, 3.0f, 0.9990f);
      spawnVoice(146.83f, 0.14f, 0.22f, 0, 6.0f, 1.0f);
    } else if (id == 3) { // UI / Rotate: delicate harp click
      spawnVoice(587.33f, 0.11f, 0.11f, 0, 4.0f, 1.0f);
    } else if (id == 4) { // Founded City: noble medieval brass/flute triad
      spawnVoice(293.66f, 0.18f, 0.95f, 1, 22.0f, 1.0f);
      spawnVoice(440.00f, 0.16f, 1.05f, 1, 28.0f, 1.0f);
      spawnVoice(587.33f, 0.15f, 1.15f, 1, 35.0f, 1.0f);
    } else if (id == 5) { // Horse hoof wooden clip-clop
      spawnVoice(240.0f, 0.15f, 0.06f, 3, 1.5f, 0.9985f);
    } else if (id == 6) { // Water droplet
      spawnVoice(480.0f, 0.14f, 0.16f, 0, 4.0f, 1.00025f);
    } else if (id == 7) { // Sword swing & metallic clash
      spawnVoice(740.0f, 0.16f, 0.12f, 0, 2.0f, 0.9991f);
      spawnVoice(320.0f, 0.15f, 0.10f, 3, 2.0f, 0.9986f);
    } else if (id == 8) { // Hurt / raid thud
      spawnVoice(116.0f, 0.26f, 0.20f, 3, 2.0f, 0.9982f);
    }
  }

  void stepAmbientSequencer() {
    // D Dorian medieval scale (Hz)
    static constexpr float kDorian[12] = {
      146.83f, 164.81f, 174.61f, 196.00f, 220.00f, 246.94f,
      261.63f, 293.66f, 329.63f, 349.23f, 392.00f, 440.00f
    };
    static constexpr int kLuteBars[32] = {
      0, 4, 7, -1, 5, 4, 2, -1,
      0, 3, 7, 8,  7, 4, 2, -1,
      0, 4, 9, -1, 7, 6, 4, -1,
      2, 4, 7, -1, 5, 4, 0, -1
    };
    static constexpr int kFluteNotes[8] = {7, 9, 11, 10, 9, 7, 6, 4};

    int idx = stepCounter & 31;
    if ((stepCounter % 16) == 0) {
      // Soft open fifth cathedral drone
      spawnVoice(146.83f, 0.07f, 2.8f, 2, 120.0f, 1.0f);
      spawnVoice(220.00f, 0.05f, 2.8f, 2, 140.0f, 1.0f);
    }
    int n = kLuteBars[idx];
    if (n >= 0) {
      spawnVoice(kDorian[n], 0.12f, 0.85f, 0, 8.0f, 1.0f);
    }
    if ((stepCounter % 6) == 2 && ((stepCounter / 6) % 3) != 2) {
      int fn = kFluteNotes[(stepCounter / 6) & 7];
      spawnVoice(kDorian[fn], 0.075f, 1.25f, 1, 45.0f, 1.0f);
    }
    ++stepCounter;
  }

  void renderStereoPCM16(int16_t* outInterleaved, int frameCount) {
    int sfx = pendingSfx.exchange(0);
    if (sfx > 0) handleSfx(sfx);

    const int samplesPerStep = std::max(1, (sampleRate * 3) / 8); // gentle ~160 BPM 8th pulse
    const float twoPiOverSr = 6.2831853f / (float)sampleRate;
    const int dLen = (sampleRate >= 40000) ? DELAY_LEN : (DELAY_LEN / 2);

    bool musOn = musicEnabled.load();
    for (int i = 0; i < frameCount; ++i) {
      if (musOn && (sampleCounter % (uint64_t)samplesPerStep) == 0) {
        stepAmbientSequencer();
      }
      ++sampleCounter;

      float dryL = 0.0f, dryR = 0.0f;
      for (int vi = 0; vi < MAX_VOICES; ++vi) {
        Voice& v = voices[vi];
        if (v.attackLeft <= 0 && v.env < 0.0003f) continue;

        float amp;
        if (v.attackLeft > 0) {
          float p = 1.0f - (float)v.attackLeft / (float)v.attackTotal;
          amp = v.targetAmp * p;
          --v.attackLeft;
          if (v.attackLeft == 0) v.env = v.targetAmp;
        } else {
          amp = v.env;
          v.env *= v.decay;
        }

        v.freq *= v.pitchSlide;
        v.phase += v.freq * twoPiOverSr;
        if (v.phase > 6.2831853f) v.phase -= 6.2831853f;

        float s = 0.0f;
        if (v.type == 0) {
          // Warm acoustic plucked lute (gentle harmonic blend + 1-pole LPF)
          float raw = std::sin(v.phase) * 0.74f + std::sin(v.phase * 2.0f) * 0.20f + std::sin(v.phase * 3.0f) * 0.06f;
          v.lpfState += 0.22f * (raw - v.lpfState);
          s = v.lpfState;
        } else if (v.type == 1) {
          // Smooth wooden recorder flute with subtle vibrato
          v.vibPhase += 5.2f * twoPiOverSr;
          if (v.vibPhase > 6.2831853f) v.vibPhase -= 6.2831853f;
          float p = v.phase + std::sin(v.vibPhase) * 0.018f;
          s = std::sin(p) * 0.88f + std::sin(p * 2.0f) * 0.10f;
        } else if (v.type == 2) {
          // Cathedral warm pad drone
          s = std::sin(v.phase) * 0.82f + std::sin(v.phase * 2.0f) * 0.14f;
        } else {
          // Warm woody/stone percussive thud (filtered low sine + soft transient)
          float raw = std::sin(v.phase) * 0.88f + nextRand() * 0.12f;
          v.lpfState += 0.16f * (raw - v.lpfState);
          s = v.lpfState;
        }

        float pan = (vi & 1) ? 0.56f : 0.44f;
        dryL += s * amp * (1.0f - pan + 0.2f);
        dryR += s * amp * (pan + 0.2f);
      }

      // Gentle stereo acoustic hall delay (subtle, never feedback-runaway)
      int rIdx = (delayIdx + dLen - (dLen / 3)) % dLen;
      float revL = delayR[delayIdx];
      float revR = delayL[rIdx];
      delayL[delayIdx] = dryL * 0.36f + revL * 0.24f;
      delayR[delayIdx] = dryR * 0.36f + revR * 0.24f;
      delayIdx = (delayIdx + 1) % dLen;

      // Soft tanh saturation limiter prevents clipping clicks permanently
      float outL = std::tanh((dryL + revL * 0.34f) * 0.92f);
      float outR = std::tanh((dryR + revR * 0.34f) * 0.92f);

      outInterleaved[i * 2]     = (int16_t)(outL * 29000.0f);
      outInterleaved[i * 2 + 1] = (int16_t)(outR * 29000.0f);
    }
  }
};
