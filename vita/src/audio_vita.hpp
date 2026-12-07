#pragma once
#include <psp2/audioout.h>
#include <psp2/kernel/threadmgr.h>
#include <atomic>
#include <cstdint>
#include "audio_synth.hpp"

struct VitaAudioEngine {
  static constexpr int SAMPLE_RATE = 48000;
  static constexpr int GRAIN = 1024;

  AudioSynthCore synth;
  std::atomic<bool> running{false};
  SceUID threadId = -1;
  int port = -1;

  static int audioThreadEntry(SceSize args, void* argp) {
    (void)args;
    auto* self = *static_cast<VitaAudioEngine**>(argp);
    self->runLoop();
    return 0;
  }

  void start() {
    if (running.load()) return;
    synth.init(SAMPLE_RATE);

    port = sceAudioOutOpenPort(
      SCE_AUDIO_OUT_PORT_TYPE_MAIN,
      GRAIN,
      SAMPLE_RATE,
      SCE_AUDIO_OUT_MODE_STEREO
    );
    if (port < 0) return;

    // Explicitly set maximum stereo channel gain (fixes quiet/broken audio on Vita hardware)
    int vols[2] = { SCE_AUDIO_OUT_MAX_VOL, SCE_AUDIO_OUT_MAX_VOL };
    sceAudioOutSetVolume(
      port,
      (SceAudioOutChannelFlag)(SCE_AUDIO_VOLUME_FLAG_L_CH | SCE_AUDIO_VOLUME_FLAG_R_CH),
      vols
    );

    running.store(true);
    VitaAudioEngine* selfPtr = this;
    // Priority 0x60 guarantees uninterrupted hardware DMA feeding during heavy 3D frames
    threadId = sceKernelCreateThread("ReinoAudioThread", audioThreadEntry, 0x60, 0x10000, 0, 0, nullptr);
    if (threadId >= 0) {
      sceKernelStartThread(threadId, sizeof(selfPtr), &selfPtr);
    } else {
      running.store(false);
      sceAudioOutReleasePort(port);
      port = -1;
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

  void triggerSfx(int id) { synth.triggerSfx(id); }
  bool isMusicEnabled() const { return synth.musicEnabled.load(); }
  void setMusicEnabled(bool on) { synth.musicEnabled.store(on); }
  bool isSfxEnabled() const { return synth.sfxEnabled.load(); }
  void setSfxEnabled(bool on) { synth.sfxEnabled.store(on); }

private:
  void runLoop() {
    alignas(64) int16_t pcm[2][GRAIN * 2]{};
    int bufIdx = 0;

    while (running.load()) {
      synth.renderStereoPCM16(pcm[bufIdx], GRAIN);
      sceAudioOutOutput(port, pcm[bufIdx]);
      bufIdx ^= 1;
    }
  }
};
