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

// ---------- Broadcast pipe: shared between the broadcast extension (writer) and plugin instances (readers) ----------
// It lives in a small file in the shared app-group folder that both sides map into memory.
typedef struct SharedTap SharedTap;

/// Opens (and creates if needed) the shared pipe at `path`. Returns NULL if it cannot be opened.
SharedTap *sharedtap_open(const char *path);
void sharedtap_close(SharedTap *s);
/// Writer (broadcast extension): interleaved stereo floats at `sampleRate`.
void sharedtap_write(SharedTap *s, const float *interleaved, int32_t frames, double sampleRate);
/// Reader (audio thread): fills `frames` samples at `hostRate`; silence when nothing is arriving.
void sharedtap_read(SharedTap *s, float *left, float *right, int32_t frames, double hostRate);
/// Total frames ever written; changes while a broadcast is running.
uint32_t sharedtap_write_pos(SharedTap *s);

// ---------- A tiny thread-safe switch (which source the plugin plays) ----------
typedef struct TapFlag TapFlag;
TapFlag *tapflag_create(int32_t value);
void tapflag_destroy(TapFlag *f);
void tapflag_set(TapFlag *f, int32_t value);
int32_t tapflag_get(TapFlag *f);

#endif
