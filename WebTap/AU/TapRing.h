#ifndef TapRing_h
#define TapRing_h
#include <stdint.h>

/// A lock-free pipe for stereo sound: the web page side writes, the audio thread reads.
typedef struct TapRing TapRing;

TapRing *tapring_create(int32_t capacityFrames);
void tapring_destroy(TapRing *r);
/// Writer side (main thread). `interleaved` holds L R L R ... Frames that do not fit are dropped.
void tapring_write(TapRing *r, const float *interleaved, int32_t frames);
/// Reader side (audio thread). Always fills `frames` samples in left and right (silence when empty).
void tapring_read(TapRing *r, float *left, float *right, int32_t frames);
int32_t tapring_available(TapRing *r);
/// How much sound to gather before playing starts, and the most to keep waiting (in frames).
void tapring_set_levels(TapRing *r, int32_t primeFrames, int32_t maxFrames);
/// Loudest sample the audio thread handed to the host since the last call (0...1).
float tapring_take_peak(TapRing *r);

#endif
