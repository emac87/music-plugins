#include "TapRing.h"
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

struct TapRing {
    float *data;                 // interleaved stereo
    int32_t capacity;            // frames, power of two
    int32_t mask;
    _Atomic uint32_t writePos;   // frames written, wraps naturally
    _Atomic uint32_t readPos;    // frames read
    _Atomic int32_t primeFrames;
    _Atomic int32_t maxFrames;
    _Atomic uint32_t peakBits;   // float bits
    int primed;                  // reader only
};

TapRing *tapring_create(int32_t capacityFrames) {
    int32_t cap = 1024;
    while (cap < capacityFrames) cap <<= 1;
    TapRing *r = (TapRing *)calloc(1, sizeof(TapRing));
    r->data = (float *)calloc((size_t)cap * 2, sizeof(float));
    r->capacity = cap;
    r->mask = cap - 1;
    atomic_store(&r->primeFrames, 4096);
    atomic_store(&r->maxFrames, cap / 2);
    return r;
}

void tapring_destroy(TapRing *r) {
    if (!r) return;
    free(r->data);
    free(r);
}

int32_t tapring_available(TapRing *r) {
    uint32_t w = atomic_load_explicit(&r->writePos, memory_order_acquire);
    uint32_t rd = atomic_load_explicit(&r->readPos, memory_order_acquire);
    return (int32_t)(w - rd);
}

void tapring_set_levels(TapRing *r, int32_t primeFrames, int32_t maxFrames) {
    if (maxFrames > r->capacity - 4096) maxFrames = r->capacity - 4096;
    if (primeFrames > maxFrames / 2) primeFrames = maxFrames / 2;
    atomic_store(&r->primeFrames, primeFrames);
    atomic_store(&r->maxFrames, maxFrames);
}

void tapring_write(TapRing *r, const float *interleaved, int32_t frames) {
    uint32_t w = atomic_load_explicit(&r->writePos, memory_order_relaxed);
    uint32_t rd = atomic_load_explicit(&r->readPos, memory_order_acquire);
    int32_t space = r->capacity - (int32_t)(w - rd);
    if (frames > space) frames = space;
    for (int32_t i = 0; i < frames; i++) {
        uint32_t p = (w + (uint32_t)i) & (uint32_t)r->mask;
        r->data[p * 2] = interleaved[i * 2];
        r->data[p * 2 + 1] = interleaved[i * 2 + 1];
    }
    atomic_store_explicit(&r->writePos, w + (uint32_t)frames, memory_order_release);
}

void tapring_read(TapRing *r, float *left, float *right, int32_t frames) {
    uint32_t rd = atomic_load_explicit(&r->readPos, memory_order_relaxed);
    uint32_t w = atomic_load_explicit(&r->writePos, memory_order_acquire);
    int32_t avail = (int32_t)(w - rd);
    int32_t prime = atomic_load_explicit(&r->primeFrames, memory_order_relaxed);
    int32_t maxF = atomic_load_explicit(&r->maxFrames, memory_order_relaxed);

    if (!r->primed) {
        if (avail >= prime) r->primed = 1;
    }
    if (r->primed && avail > maxF) {          // fell too far behind: jump ahead to keep the delay short
        rd = w - (uint32_t)prime;
        avail = prime;
    }
    int32_t n = 0;
    if (r->primed) {
        n = avail < frames ? avail : frames;
        float peak = 0;
        for (int32_t i = 0; i < n; i++) {
            uint32_t p = (rd + (uint32_t)i) & (uint32_t)r->mask;
            float l = r->data[p * 2], rr = r->data[p * 2 + 1];
            left[i] = l; right[i] = rr;
            float a = fabsf(l), b = fabsf(rr);
            if (a > peak) peak = a;
            if (b > peak) peak = b;
        }
        rd += (uint32_t)n;
        if (n < frames) r->primed = 0;       // ran dry: gather again before playing
        if (peak > 0) {
            uint32_t oldBits = atomic_load_explicit(&r->peakBits, memory_order_relaxed);
            float old; memcpy(&old, &oldBits, 4);
            if (peak > old) {
                uint32_t nb; memcpy(&nb, &peak, 4);
                atomic_store_explicit(&r->peakBits, nb, memory_order_relaxed);
            }
        }
    }
    for (int32_t i = n; i < frames; i++) { left[i] = 0; right[i] = 0; }
    atomic_store_explicit(&r->readPos, rd, memory_order_release);
}

float tapring_take_peak(TapRing *r) {
    uint32_t bits = atomic_exchange(&r->peakBits, 0);
    float f; memcpy(&f, &bits, 4);
    return f;
}
