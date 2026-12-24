// development: what amplitude the audio policy gives STREAM_MUSIC at each step, with 13 steps and with
// 50 (AudioFlinger's stream volume on music's output); the range and the step are put back after
#include <stdio.h>
#include <stdlib.h>

#include "../platform/aosp_begin.h"
#include <binder/ProcessState.h>
#include <media/AudioSystem.h>
#include "../platform/aosp_end.h"

using android::AudioSystem;

int main(int argc, char** argv) {
  android::ProcessState::self()->startThreadPool();
  audio_devices_t dev = audio_devices_t(AudioSystem::getDevicesForStream(AUDIO_STREAM_MUSIC));
  audio_io_handle_t out = AudioSystem::getOutput(AUDIO_STREAM_MUSIC);
  int was = 0;
  AudioSystem::getStreamVolumeIndex(AUDIO_STREAM_MUSIC, &was, dev);
  printf("device %x output %d step now %d\n", dev, int(out), was);
  const int maxes[] = {13, 50};
  for (int max : maxes) {
    AudioSystem::initStreamVolume(AUDIO_STREAM_MUSIC, 0, max);
    printf("max %d:", max);
    for (int i = 0; i <= max; i++) {
      AudioSystem::setStreamVolumeIndex(AUDIO_STREAM_MUSIC, i, dev);
      float v = -1;
      AudioSystem::getStreamVolume(AUDIO_STREAM_MUSIC, &v, out);
      printf(" %d=%.4f", i, v);
    }
    printf("\n");
  }
  AudioSystem::initStreamVolume(AUDIO_STREAM_MUSIC, 0, 13);
  AudioSystem::setStreamVolumeIndex(AUDIO_STREAM_MUSIC, was, dev);
  printf("back at %d of 13\n", was);
  return 0;
}
