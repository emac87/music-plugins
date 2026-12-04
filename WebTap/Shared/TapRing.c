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

// ---------------------------------------------------------------------------------------------
// Broadcast pipe
// ---------------------------------------------------------------------------------------------
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#define SHARED_MAGIC 0x57544232u          /* "WTB2" */
#define SHARED_FRAMES 65536               /* power of two, about 1.4 s */

typedef struct {
    uint32_t magic;
    uint32_t capacity;
    _Atomic uint32_t writePos;            /* frames written, wraps naturally */
    _Atomic uint32_t rateHz;              /* sample rate of the stored sound */
    uint32_t reserved[12];
    float data[SHARED_FRAMES * 2];
} SharedBlock;

struct SharedTap {
    SharedBlock *block;
    /* reader's own state (each plugin instance has its own) */
    double readPos;                       /* fractional frame position in writer frames */
    int primed;
    uint32_t lastWrite;
    int idleCalls;
};

SharedTap *sharedtap_open(const char *path) {
    int fd = open(path, O_RDWR | O_CREAT, 0644);
    if (fd < 0) return NULL;
    struct stat st;
    if (fstat(fd, &st) != 0) { close(fd); return NULL; }
    if ((size_t)st.st_size != sizeof(SharedBlock)) {
        if (ftruncate(fd, (off_t)sizeof(SharedBlock)) != 0) { close(fd); return NULL; }
    }
    void *mem = mmap(NULL, sizeof(SharedBlock), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (mem == MAP_FAILED) return NULL;
    SharedBlock *b = (SharedBlock *)mem;
    if (b->magic != SHARED_MAGIC || b->capacity != SHARED_FRAMES) {
        memset(b, 0, sizeof(SharedBlock));
        b->capacity = SHARED_FRAMES;
        b->magic = SHARED_MAGIC;
    }
    SharedTap *s = (SharedTap *)calloc(1, sizeof(SharedTap));
    s->block = b;
    s->lastWrite = atomic_load(&b->writePos);
    return s;
}

void sharedtap_close(SharedTap *s) {
    if (!s) return;
    munmap(s->block, sizeof(SharedBlock));
    free(s);
}

uint32_t sharedtap_write_pos(SharedTap *s) {
    return s ? atomic_load_explicit(&s->block->writePos, memory_order_acquire) : 0;
}

void sharedtap_write(SharedTap *s, const float *interleaved, int32_t frames, double sampleRate) {
    if (!s || frames <= 0) return;
    SharedBlock *b = s->block;
    if (frames > SHARED_FRAMES / 2) { interleaved += (frames - SHARED_FRAMES / 2) * 2; frames = SHARED_FRAMES / 2; }
    uint32_t w = atomic_load_explicit(&b->writePos, memory_order_relaxed);
    for (int32_t i = 0; i < frames; i++) {
        uint32_t p = (w + (uint32_t)i) & (SHARED_FRAMES - 1);
        b->data[p * 2] = interleaved[i * 2];
        b->data[p * 2 + 1] = interleaved[i * 2 + 1];
    }
    atomic_store_explicit(&b->rateHz, (uint32_t)(sampleRate + 0.5), memory_order_relaxed);
    atomic_store_explicit(&b->writePos, w + (uint32_t)frames, memory_order_release);
}

void sharedtap_read(SharedTap *s, float *left, float *right, int32_t frames, double hostRate) {
    int32_t done = 0;
    if (s) {
        SharedBlock *b = s->block;
        uint32_t w = atomic_load_explicit(&b->writePos, memory_order_acquire);
        double rate = (double)atomic_load_explicit(&b->rateHz, memory_order_relaxed);
        if (rate < 8000) rate = 44100;
        if (hostRate < 8000) hostRate = 48000;
        double step = rate / hostRate;
        double target = rate * 0.10;                 /* stay about 100 ms behind the writer */
        double maxBehind = rate * 0.35;

        if (w != s->lastWrite) { s->lastWrite = w; s->idleCalls = 0; }
        else if (++s->idleCalls > 200) { s->primed = 0; }   /* writer stopped: start fresh next time */

        /* distance between writer and reader, in writer frames (reader position is kept modulo 2^32) */
        double behind = (double)(uint32_t)(w - (uint32_t)(int64_t)s->readPos) - (s->readPos - (double)(int64_t)s->readPos);
        /* primed: 0 = nothing arriving, 2 = gathering a cushion, 1 = playing */
        if (s->primed == 0) {
            if (s->idleCalls == 0) {                 /* sound just started arriving: begin at the newest point */
                s->readPos = (double)w;
                s->primed = 2;
                behind = 0;
            }
        } else if (behind > maxBehind || behind > (double)SHARED_FRAMES - 4096 || behind < -1.0) {
            s->readPos = (double)(uint32_t)(w - (uint32_t)target);
            behind = target;
            s->primed = 1;
        }
        if (s->primed == 2 && behind >= target) s->primed = 1;
        if (s->primed == 1) {
            while (done < frames && behind > 2.0) {
                uint32_t i0 = (uint32_t)(int64_t)s->readPos;
                float frac = (float)(s->readPos - (double)(int64_t)s->readPos);
                uint32_t a = i0 & (SHARED_FRAMES - 1), c = (i0 + 1) & (SHARED_FRAMES - 1);
                left[done] = b->data[a * 2] + (b->data[c * 2] - b->data[a * 2]) * frac;
                right[done] = b->data[a * 2 + 1] + (b->data[c * 2 + 1] - b->data[a * 2 + 1]) * frac;
                done++;
                s->readPos += step;
                behind -= step;
                if (s->readPos >= 4294967296.0) s->readPos -= 4294967296.0;
            }
            if (done < frames) s->primed = 2;        /* ran dry: gather a cushion again */
        }
    }
    for (int32_t i = done; i < frames; i++) { left[i] = 0; right[i] = 0; }
}

// ---------------------------------------------------------------------------------------------
// Switch
// ---------------------------------------------------------------------------------------------
struct TapFlag { _Atomic int32_t value; };
TapFlag *tapflag_create(int32_t value) { TapFlag *f = (TapFlag *)calloc(1, sizeof(TapFlag)); atomic_store(&f->value, value); return f; }
void tapflag_destroy(TapFlag *f) { free(f); }
void tapflag_set(TapFlag *f, int32_t value) { atomic_store_explicit(&f->value, value, memory_order_relaxed); }
int32_t tapflag_get(TapFlag *f) { return atomic_load_explicit(&f->value, memory_order_relaxed); }
