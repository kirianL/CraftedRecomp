// The host's audio output (audio.h): one logical SDL3 playback device on the selected output, shared by every stream
// bound to it (SDL mixes them): one PCM16 stream per guest audio out (audout.c, which queues the game's PCM here and gives
// buffers back as the device pulls them) and one float stream per audio renderer (audio_mixer.c, which the device pulls
// its mix from); and the CRAFTED_AUDIO_DUMP WAV writer, fed from the shared device's postmix, so a windowed dump holds
// every stream as played. Only windowed runs open a device: with --null-gfx, or CRAFTED_AUDIO=0, the open calls return
// NULL, audout.c releases buffers on the host clock and the renderer mixes nothing, so headless runs stay silent and
// deterministic.
#include "audio.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cfg.h"
#include "gfx.h"
#include "host.h"
#include "platform/platform.h"

#define PULL_CHANNELS_MAX 8
#define AUDIO_STALL_NS 2000000000ull
#define AUDIO_REOPEN_COOLDOWN_NS 2000000000ull

struct AudioDev {
    AudioDev *next;
    float guest_gain;
    int movie;
    SDL_AudioStream *stream;
    unsigned frame_bytes;
    int32_t bound;                      // audio_dev_pause: a paused stream is unbound, the others play on
    int32_t paused;                     // requested pause state, preserved across device reopen
    uint64_t put;                       // bytes queued to the stream since open (the caller's lock)
    volatile int32_t want;              // 1 while the guest has buffers queued: a device request that finds the stream
                                        // short then is an underrun
    volatile int64_t underrun_bytes, underruns;
    AudioPullFn pull;                   // pull streams (audio_dev_open_pull): fills the device's request
    void *pull_ud;
};

static volatile int32_t g_sdl_audio;   // 1 initialised, -1 failed
// The shared logical device, opened by the first stream and closed with the last. g_lock is a spin lock: opening and
// closing are rare and short. Callbacks (on_get, on_pull, on_postmix) and audio_stall_info never take g_lock.
static volatile int32_t g_lock;
static SDL_AudioDeviceID g_device;
static int g_users;
static AudioDev *streams;
static uint64_t g_last_cb_ns;          // monotonic ns of the last SDL device callback (0 before first open/cb)
static uint64_t g_cb_count;            // total SDL device callbacks invoked
static uint64_t g_reopen_count;        // total successful device reopens
static uint64_t g_api_err_count;       // total SDL audio API errors
static uint64_t g_active_streams;      // atomic mirror of live AudioDev streams
static uint32_t g_dev_rate;            // opened device sample rate (Hz)
static uint32_t g_dev_frames;          // opened device buffer period (frames)
static uint64_t g_stream_underruns;    // atomic aggregate of push-stream underruns
static uint64_t g_stream_underrun_bytes; // atomic aggregate of push-stream silence bytes
static uint64_t g_open_ns;             // monotonic ns when the current device opened
static uint64_t g_last_reopen_ns;      // guarded by g_lock: rate-limits reopen attempts
static int32_t g_test_loss_state;      // 0 unparsed, 1 armed (one-shot), -1 disabled or consumed
static uint64_t g_test_loss_delay_ns;

enum {
    AUDIO_RECOVER_TEST_LOSS = 1,
    AUDIO_RECOVER_API_ERR = 2,
    AUDIO_RECOVER_STALL = 3,
    AUDIO_RECOVER_RETRY = 4,
};

static int audio_wanted(void) {
    return !rt_config()->null_gfx && cfg_bool("CRAFTED_AUDIO");
}

static void lock(void) { while (plat_cas32(&g_lock, 1, 0) != 0) plat_yield(); }   // 0 -> 1
static void unlock(void) { plat_xchg32(&g_lock, 0); }

static void note_cb_tick(void) {
    uint64_t now = plat_now_ns();
    __atomic_store_n(&g_last_cb_ns, now ? now : 1, __ATOMIC_RELEASE);
    __atomic_add_fetch(&g_cb_count, 1, __ATOMIC_RELAXED);
}

static int test_loss_should_fire(uint64_t now_ns) {
    int32_t st = __atomic_load_n(&g_test_loss_state, __ATOMIC_ACQUIRE);
    if (st < 0) return 0;
    if (st == 0) {
        const char *v = cfg_get("CRAFTED_TEST_AUDIO_LOSS");
        int32_t next = -1;
        uint64_t delay_ns = 0;
        if (v && *v && !cfg_ci_eq(v, "0") && !cfg_ci_eq(v, "off") && !cfg_ci_eq(v, "false") && !cfg_ci_eq(v, "no")) {
            if (cfg_ci_eq(v, "1") || cfg_ci_eq(v, "once") || cfg_ci_eq(v, "true") || cfg_ci_eq(v, "on") ||
                cfg_ci_eq(v, "yes")) {
                next = 1;
                delay_ns = 0;
            } else {
                char *end = NULL;
                unsigned long long n = strtoull(v, &end, 10);
                if (end && end != v && n > 0) {
                    while (*end == ' ' || *end == '\t') end++;
                    if (!*end || cfg_ci_eq(end, "ms")) {
                        delay_ns = (n > UINT64_MAX / 1000000ull) ? UINT64_MAX : (uint64_t)n * 1000000ull;
                        next = 1;
                    } else if (cfg_ci_eq(end, "s")) {
                        delay_ns = (n > UINT64_MAX / 1000000000ull) ? UINT64_MAX : (uint64_t)n * 1000000000ull;
                        next = 1;
                    }
                }
            }
        }
        if (next > 0) __atomic_store_n(&g_test_loss_delay_ns, delay_ns, __ATOMIC_RELEASE);
        __atomic_compare_exchange_n(&g_test_loss_state, &st, next, 0, __ATOMIC_RELEASE, __ATOMIC_ACQUIRE);
        st = __atomic_load_n(&g_test_loss_state, __ATOMIC_ACQUIRE);
        if (st < 0) return 0;
    }
    uint64_t open_ns = __atomic_load_n(&g_open_ns, __ATOMIC_ACQUIRE);
    if (!open_ns) return 0;
    uint64_t delay_ns = __atomic_load_n(&g_test_loss_delay_ns, __ATOMIC_ACQUIRE);
    if (now_ns < open_ns || now_ns - open_ns < delay_ns) return 0;
    int32_t expected = 1;
    return __atomic_compare_exchange_n(&g_test_loss_state, &expected, -1, 0, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED);
}

// Master gain belongs to the shared device. Guest streams retain their own gains, even while muted.
static void device_volume(void) {
    if (!g_device) return;
    int volume = cfg_int("CRAFTED_VOLUME");
    if (cfg_bool("CRAFTED_BACKGROUND_MUTE") && !gfx_window_focused()) volume = 0;
    float gain = volume <= 0 ? 0 : volume >= 100 ? 1 : volume / 100.0f;
    if (!SDL_SetAudioDeviceGain(g_device, gain)) {
        __atomic_add_fetch(&g_api_err_count, 1, __ATOMIC_RELAXED);
        rt_log("audio: cannot set volume: %s", SDL_GetError());
    }
}

// Wwise sends its final stereo mix through audout. The separate UE renderer carries the movie soundtrack.
// Keep the guest volume multiplier when the player changes either channel.
static void stream_volume(AudioDev *d) {
    if (!d || !d->stream) return;
    int volume = cfg_int(d->movie ? "CRAFTED_MOVIE_VOLUME" : "CRAFTED_GAME_VOLUME");
    float gain = volume <= 0 ? 0 : volume >= 100 ? 1 : volume / 100.0f;
    if (!SDL_SetAudioStreamGain(d->stream, gain * d->guest_gain)) {
        __atomic_add_fetch(&g_api_err_count, 1, __ATOMIC_RELAXED);
        rt_log("audio: cannot set stream gain: %s", SDL_GetError());
    }
}

void audio_apply_volume(void) {
    lock();
    if (g_device) device_volume();
    for (AudioDev *d = streams; d; d = d->next) stream_volume(d);
    unlock();
}

// Lock-free summary for watchdog / stall dumps (never acquires g_lock).
void audio_stall_info(char *buf, size_t cap) {
    if (!buf || !cap) return;
    uint64_t cb = __atomic_load_n(&g_cb_count, __ATOMIC_RELAXED);
    uint64_t last_ns = __atomic_load_n(&g_last_cb_ns, __ATOMIC_ACQUIRE);
    uint64_t reopens = __atomic_load_n(&g_reopen_count, __ATOMIC_RELAXED);
    uint64_t errs = __atomic_load_n(&g_api_err_count, __ATOMIC_RELAXED);
    SDL_AudioDeviceID dev = __atomic_load_n(&g_device, __ATOMIC_ACQUIRE);
    uint64_t now = plat_now_ns();
    uint64_t age_ms = (last_ns && now > last_ns) ? (now - last_ns) / 1000000ull : 0;
    if (!dev && !cb && !reopens && !errs) {
        snprintf(buf, cap, "closed");
        return;
    }
    snprintf(buf, cap, "dev=%s cb=%llu last_cb_ms=%llu reopens=%llu errs=%llu", dev ? "open" : "lost",
             (unsigned long long)cb, (unsigned long long)age_ms, (unsigned long long)reopens,
             (unsigned long long)errs);
}

// Weak references so standalone harnesses including audio_sdl.c directly still link cleanly.
extern void audio_mixer_health(AudioHealth *out) __attribute__((weak));
extern void audout_health(AudioHealth *out) __attribute__((weak));

void audio_sdl_health(AudioHealth *out) {
    if (!out) return;
    out->sdl_state = __atomic_load_n(&g_sdl_audio, __ATOMIC_ACQUIRE);
    out->device_open = __atomic_load_n(&g_device, __ATOMIC_ACQUIRE) != 0;
    out->active_streams = __atomic_load_n(&g_active_streams, __ATOMIC_RELAXED);
    out->sample_rate = __atomic_load_n(&g_dev_rate, __ATOMIC_RELAXED);
    out->buffer_frames = __atomic_load_n(&g_dev_frames, __ATOMIC_RELAXED);
    out->callbacks = __atomic_load_n(&g_cb_count, __ATOMIC_RELAXED);
    out->last_cb_ns = __atomic_load_n(&g_last_cb_ns, __ATOMIC_ACQUIRE);
    out->reopens = __atomic_load_n(&g_reopen_count, __ATOMIC_RELAXED);
    out->api_errors = __atomic_load_n(&g_api_err_count, __ATOMIC_RELAXED);
    out->stream_underruns = __atomic_load_n(&g_stream_underruns, __ATOMIC_RELAXED);
    out->stream_underrun_bytes = __atomic_load_n(&g_stream_underrun_bytes, __ATOMIC_RELAXED);
    audio_stall_info(out->stall, sizeof out->stall);
}

void audio_health_summary(char *buf, size_t cap) {
    if (!buf || !cap) return;
    AudioHealth h;
    memset(&h, 0, sizeof h);
    audio_sdl_health(&h);
    if (audio_mixer_health) audio_mixer_health(&h);
    if (audout_health) audout_health(&h);
    uint64_t now = plat_now_ns();
    uint64_t cb_age_ms = (h.last_cb_ns && now > h.last_cb_ns) ? (now - h.last_cb_ns) / 1000000ull : 0;
    snprintf(buf, cap,
             "dev=%s rate=%u buf=%u streams=%llu cb=%llu last_cb_ms=%llu reopens=%llu errs=%llu "
             "str_ur=%llu(%lluB) mix_ur=%llu mix_sil=%llu mix_ov=%llu mix_skip=%llu mix_q=%llu "
             "out_stalls=%llu out_stuck=%llu",
             h.device_open ? "open" : (h.callbacks || h.reopens || h.api_errors ? "lost" : "closed"),
             (unsigned)h.sample_rate, (unsigned)h.buffer_frames,
             (unsigned long long)h.active_streams, (unsigned long long)h.callbacks,
             (unsigned long long)cb_age_ms, (unsigned long long)h.reopens,
             (unsigned long long)h.api_errors, (unsigned long long)h.stream_underruns,
             (unsigned long long)h.stream_underrun_bytes, (unsigned long long)h.mixer_underruns,
             (unsigned long long)h.mixer_missing_frames, (unsigned long long)h.mixer_overruns,
             (unsigned long long)h.mixer_skipped_frames, (unsigned long long)h.mixer_queued_frames,
             (unsigned long long)h.audout_stalls, (unsigned long long)h.audout_stuck);
}

// The device thread asks the stream for more than it holds: count the bytes of silence it plays instead.
static void SDLCALL on_get(void *ud, SDL_AudioStream *s, int additional, int total) {
    (void)s, (void)total;
    note_cb_tick();
    AudioDev *d = ud;
    if (additional <= 0 || !plat_cas32(&d->want, 0, 0)) return;
    __atomic_add_fetch(&d->underrun_bytes, additional, __ATOMIC_RELAXED);
    __atomic_add_fetch(&d->underruns, 1, __ATOMIC_RELAXED);
    __atomic_add_fetch(&g_stream_underrun_bytes, (uint64_t)additional, __ATOMIC_RELAXED);
    __atomic_add_fetch(&g_stream_underruns, 1, __ATOMIC_RELAXED);
}

// A pull stream: the device thread takes `additional` bytes, which the owner's callback fills at once.
static void SDLCALL on_pull(void *ud, SDL_AudioStream *s, int additional, int total) {
    (void)total;
    note_cb_tick();
    AudioDev *d = ud;
    float tmp[PULL_CHANNELS_MAX * 1024];
    const unsigned chunk = (unsigned)(sizeof tmp / d->frame_bytes);
    while (additional > 0) {
        unsigned frames = (unsigned)additional / d->frame_bytes;
        if (!frames) break;
        if (frames > chunk) frames = chunk;
        d->pull(d->pull_ud, tmp, frames);
        if (!SDL_PutAudioStreamData(s, tmp, (int)(frames * d->frame_bytes))) {
            __atomic_add_fetch(&g_api_err_count, 1, __ATOMIC_RELAXED);
            break;
        }
        additional -= (int)(frames * d->frame_bytes);
    }
}

// The device's final mix, as played (underruns included): CRAFTED_AUDIO_DUMP in a windowed run.
static void SDLCALL on_postmix(void *ud, const SDL_AudioSpec *spec, float *buffer, int bytes) {
    (void)ud;
    note_cb_tick();
    audio_dump_write(buffer, (uint32_t)bytes, AUDIO_DUMP_F32, (unsigned)spec->channels, (unsigned)spec->freq);
}

static int stream_bind_locked(AudioDev *d) {
    if (!g_device || !d || !d->stream) return 0;
    if (!SDL_BindAudioStream(g_device, d->stream)) {
        __atomic_add_fetch(&g_api_err_count, 1, __ATOMIC_RELAXED);
        rt_log("audio: cannot bind a stream to the output: %s", SDL_GetError());
        return 0;
    }
    __atomic_store_n(&d->bound, 1, __ATOMIC_RELEASE);
    return 1;
}

static SDL_AudioDeviceID device_open_locked(void) {
    SDL_AudioDeviceID dev = 0;
    int index = atoi(cfg_start_value("CRAFTED_OUTPUT_DEVICE"));
    if (index > 0) {
        int n = 0;
        SDL_AudioDeviceID *ids = SDL_GetAudioPlaybackDevices(&n);
        if (ids && index <= n) dev = SDL_OpenAudioDevice(ids[index - 1], NULL);
        SDL_free(ids);
        if (!dev) rt_log("audio: output %d unavailable, following the system default", index);
    }
    if (!dev) dev = SDL_OpenAudioDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, NULL);
    if (!dev) {
        __atomic_add_fetch(&g_api_err_count, 1, __ATOMIC_RELAXED);
        rt_log("audio: no output, cannot open the default playback device: %s", SDL_GetError());
        return 0;
    }
    __atomic_store_n(&g_device, dev, __ATOMIC_RELEASE);
    device_volume();
    SDL_AudioSpec spec;
    int period = 0;
    if (SDL_GetAudioDeviceFormat(g_device, &spec, &period)) {
        __atomic_store_n(&g_dev_rate, spec.freq > 0 ? (uint32_t)spec.freq : 0, __ATOMIC_RELAXED);
        __atomic_store_n(&g_dev_frames, period > 0 ? (uint32_t)period : 0, __ATOMIC_RELAXED);
        rt_log("audio: output %s, %d Hz x%d, period %d frames; SDL converts and mixes every stream into it",
               SDL_GetAudioDeviceName(g_device) ? SDL_GetAudioDeviceName(g_device) : "default", spec.freq,
               spec.channels, period);
    }
    if (audio_dump_on()) SDL_SetAudioPostmixCallback(g_device, on_postmix, NULL);
    uint64_t now = plat_now_ns();
    __atomic_store_n(&g_open_ns, now ? now : 1, __ATOMIC_RELEASE);
    __atomic_store_n(&g_last_cb_ns, now ? now : 1, __ATOMIC_RELEASE);
    return dev;
}

static int device_reopen_locked(const char *why) {
    uint64_t now = plat_now_ns();
    if (g_last_reopen_ns && now >= g_last_reopen_ns && now - g_last_reopen_ns < AUDIO_REOPEN_COOLDOWN_NS) return 0;
    g_last_reopen_ns = now ? now : 1;

    for (AudioDev *d = streams; d; d = d->next) {
        if (d->stream && __atomic_load_n(&d->bound, __ATOMIC_ACQUIRE)) {
            SDL_UnbindAudioStream(d->stream);
            __atomic_store_n(&d->bound, 0, __ATOMIC_RELEASE);
        }
    }
    if (g_device) {
        if (audio_dump_on()) SDL_SetAudioPostmixCallback(g_device, NULL, NULL);
        SDL_CloseAudioDevice(g_device);
        __atomic_store_n(&g_device, 0, __ATOMIC_RELEASE);
    }

    if (!device_open_locked()) {
        rt_log("audio: device lost (%s), reopen failed; retrying in %llu ms", why,
               (unsigned long long)(AUDIO_REOPEN_COOLDOWN_NS / 1000000ull));
        return 0;
    }

    int rebound = 0;
    for (AudioDev *d = streams; d; d = d->next) {
        if (!d->stream || __atomic_load_n(&d->paused, __ATOMIC_ACQUIRE)) continue;
        if (stream_bind_locked(d)) {
            stream_volume(d);
            rebound++;
        }
    }
    uint64_t after = plat_now_ns();
    __atomic_store_n(&g_last_cb_ns, after ? after : 1, __ATOMIC_RELEASE);
    uint64_t count = __atomic_add_fetch(&g_reopen_count, 1, __ATOMIC_RELAXED);
    rt_log("audio: device lost, reopened (%s, streams=%d, reopen#%llu)", why, rebound, (unsigned long long)count);
    return 1;
}

static int audio_recover_if_needed(int kind, const char *why) {
    lock();
    int do_reopen = 0;
    const char *reason = why;
    SDL_AudioDeviceID dev = __atomic_load_n(&g_device, __ATOMIC_ACQUIRE);
    if (kind == AUDIO_RECOVER_TEST_LOSS || kind == AUDIO_RECOVER_API_ERR) {
        do_reopen = g_users > 0;
    } else if (kind == AUDIO_RECOVER_RETRY) {
        do_reopen = !dev && g_users > 0;
    } else if (kind == AUDIO_RECOVER_STALL) {
        if (dev && g_users > 0) {
            uint64_t now = plat_now_ns();
            uint64_t last_cb = __atomic_load_n(&g_last_cb_ns, __ATOMIC_ACQUIRE);
            if (last_cb && now > last_cb && now - last_cb > AUDIO_STALL_NS) {
                SDL_AudioSpec spec = {0};
                int period = 0;
                if (!SDL_GetAudioDeviceFormat(dev, &spec, &period)) reason = "device callback stalled (format failed)";
                do_reopen = 1;
            }
        }
    }
    int ok = do_reopen ? device_reopen_locked(reason) : 0;
    unlock();
    return ok;
}

static void audio_health_check(AudioDev *d, int queued) {
    if (!d || __atomic_load_n(&d->paused, __ATOMIC_ACQUIRE)) return;
    uint64_t now = plat_now_ns();
    SDL_AudioDeviceID dev = __atomic_load_n(&g_device, __ATOMIC_ACQUIRE);
    if (!dev) {
        audio_recover_if_needed(AUDIO_RECOVER_RETRY, "retry after open failure");
        return;
    }
    if (__atomic_load_n(&d->bound, __ATOMIC_ACQUIRE) && test_loss_should_fire(now)) {
        rt_log("audio: CRAFTED_TEST_AUDIO_LOSS triggered, simulating device loss");
        audio_recover_if_needed(AUDIO_RECOVER_TEST_LOSS, "CRAFTED_TEST_AUDIO_LOSS");
        return;
    }
    if (!__atomic_load_n(&d->bound, __ATOMIC_ACQUIRE)) return;
    if (cfg_bool("CRAFTED_BACKGROUND_MUTE") && !gfx_window_focused()) return;
    int active = d->pull != NULL || (d->put > 0 && (queued > 0 || plat_cas32(&d->want, 0, 0) != 0));
    if (!active) return;
    uint64_t last_cb = __atomic_load_n(&g_last_cb_ns, __ATOMIC_ACQUIRE);
    if (last_cb && now > last_cb && now - last_cb > AUDIO_STALL_NS) {
        audio_recover_if_needed(AUDIO_RECOVER_STALL, "device callback stalled");
    }
}

// The shared device, opened on first use; 0 when there is none. Takes a user reference on success.
static SDL_AudioDeviceID device_get(void) {
    lock();
    int32_t st = __atomic_load_n(&g_sdl_audio, __ATOMIC_ACQUIRE);
    if (!st) {
        st = SDL_InitSubSystem(SDL_INIT_AUDIO) ? 1 : -1;
        if (st < 0) rt_log("audio: no output, SDL audio init failed: %s", SDL_GetError());
        else rt_log("audio: SDL driver %s", SDL_GetCurrentAudioDriver());
        __atomic_store_n(&g_sdl_audio, st, __ATOMIC_RELEASE);
    }
    if (st > 0 && !g_device) device_open_locked();
    SDL_AudioDeviceID id = st > 0 ? g_device : 0;
    if (id) g_users++;
    unlock();
    return id;
}

static void device_put(void) {
    lock();
    if (g_users > 0) g_users--;
    if (!g_users && g_device) {
        if (audio_dump_on()) SDL_SetAudioPostmixCallback(g_device, NULL, NULL);
        SDL_CloseAudioDevice(g_device);
        __atomic_store_n(&g_device, 0, __ATOMIC_RELEASE);
    }
    unlock();
}

static AudioDev *stream_new(SDL_AudioFormat format, unsigned channels, unsigned rate) {
    if (!audio_wanted()) return NULL;
    if (!device_get()) return NULL;
    AudioDev *d = calloc(1, sizeof *d);
    if (!d) rt_fatal("audio: allocation");
    SDL_AudioSpec spec = {format, (int)channels, (int)rate};
    d->frame_bytes = (unsigned)SDL_AUDIO_BYTESIZE(format) * channels;
    d->stream = SDL_CreateAudioStream(&spec, NULL);
    if (!d->stream) {
        rt_log("audio: no output, cannot create a stream: %s", SDL_GetError());
        free(d);
        device_put();
        return NULL;
    }
    d->movie = format == SDL_AUDIO_F32;
    d->guest_gain = 1;
    lock();
    stream_volume(d);
    d->next = streams;
    streams = d;
    __atomic_add_fetch(&g_active_streams, 1, __ATOMIC_RELAXED);
    unlock();
    return d;
}

AudioDev *audio_dev_open(unsigned channels) {
    AudioDev *d = stream_new(SDL_AUDIO_S16LE, channels, AUDIO_RATE);
    if (!d) return NULL;
    SDL_SetAudioStreamGetCallback(d->stream, on_get, d);
    lock();
    stream_bind_locked(d);
    unlock();
    return d;
}

AudioDev *audio_dev_open_pull(unsigned channels, unsigned rate, AudioPullFn pull, void *ud) {
    if (!channels || channels > PULL_CHANNELS_MAX) return NULL;
    AudioDev *d = stream_new(SDL_AUDIO_F32, channels, rate);
    if (!d) return NULL;
    d->pull = pull;
    d->pull_ud = ud;
    SDL_SetAudioStreamGetCallback(d->stream, on_pull, d);
    lock();
    int ok = stream_bind_locked(d);
    unlock();
    if (!ok) {
        audio_dev_close(d);
        return NULL;
    }
    return d;
}

int audio_dev_period(AudioDev *d, unsigned *rate) {
    SDL_AudioSpec dev = {0};
    int period = 0;
    lock();
    if (g_device) SDL_GetAudioDeviceFormat(g_device, &dev, &period);
    unlock();
    (void)d;
    if (rate) *rate = dev.freq > 0 ? (unsigned)dev.freq : AUDIO_RATE;
    return period;
}

void audio_dev_put(AudioDev *d, const void *pcm, uint32_t bytes) {
    if (!d || !d->stream) return;
    if (bytes) {
        if (SDL_PutAudioStreamData(d->stream, pcm, (int)bytes)) {
            d->put += bytes;
        } else {
            __atomic_add_fetch(&g_api_err_count, 1, __ATOMIC_RELAXED);
            rt_log("audio: put stream data failed: %s", SDL_GetError());
            if (audio_recover_if_needed(AUDIO_RECOVER_API_ERR, "put error") &&
                SDL_PutAudioStreamData(d->stream, pcm, (int)bytes)) {
                d->put += bytes;
            }
            return;
        }
    }
    int q = SDL_GetAudioStreamQueued(d->stream);
    if (q < 0) {
        __atomic_add_fetch(&g_api_err_count, 1, __ATOMIC_RELAXED);
        audio_recover_if_needed(AUDIO_RECOVER_API_ERR, "queued error");
        return;
    }
    audio_health_check(d, q);
}

uint64_t audio_dev_consumed(AudioDev *d) {
    if (!d || !d->stream) return 0;
    int q = SDL_GetAudioStreamQueued(d->stream);
    if (q < 0) {
        __atomic_add_fetch(&g_api_err_count, 1, __ATOMIC_RELAXED);
        audio_recover_if_needed(AUDIO_RECOVER_API_ERR, "queued error");
        q = 0;
    } else {
        audio_health_check(d, q);
    }
    return (uint64_t)q > d->put ? 0 : d->put - (uint64_t)q;
}

void audio_dev_clear(AudioDev *d) {
    if (!d || !d->stream) return;
    if (!SDL_ClearAudioStream(d->stream)) {
        __atomic_add_fetch(&g_api_err_count, 1, __ATOMIC_RELAXED);
        rt_log("audio: clear stream failed: %s", SDL_GetError());
    }
}

void audio_dev_want(AudioDev *d, int want) { plat_xchg32(&d->want, want ? 1 : 0); }

// Pausing one stream must not pause the others on the shared device: a paused stream is unbound, and keeps what it has
// queued until it is bound again.
void audio_dev_pause(AudioDev *d, int paused) {
    if (!d || !d->stream) return;
    lock();
    __atomic_store_n(&d->paused, paused ? 1 : 0, __ATOMIC_RELEASE);
    if (paused && __atomic_load_n(&d->bound, __ATOMIC_ACQUIRE)) {
        SDL_UnbindAudioStream(d->stream);
        __atomic_store_n(&d->bound, 0, __ATOMIC_RELEASE);
    } else if (!paused && !__atomic_load_n(&d->bound, __ATOMIC_ACQUIRE)) {
        stream_bind_locked(d);
    }
    unlock();
}

void audio_dev_gain(AudioDev *d, float gain) {
    lock();
    d->guest_gain = gain;
    stream_volume(d);
    unlock();
}

void audio_dev_underruns(AudioDev *d, uint64_t *count, uint64_t *bytes) {
    *count = (uint64_t)__atomic_load_n(&d->underruns, __ATOMIC_RELAXED);
    *bytes = (uint64_t)__atomic_load_n(&d->underrun_bytes, __ATOMIC_RELAXED);
}

void audio_dev_close(AudioDev *d) {
    if (!d) return;
    lock();
    AudioDev **link = &streams;
    while (*link != d) link = &(*link)->next;
    *link = d->next;
    __atomic_sub_fetch(&g_active_streams, 1, __ATOMIC_RELAXED);
    unlock();
    SDL_DestroyAudioStream(d->stream);   // unbinds it; returns once a running callback of it has finished
    free(d);
    device_put();
}

// ---- CRAFTED_AUDIO_DUMP: a WAV of the output. The header is rewritten every half second of samples, so a run that
// ends without audio_dump_finish (a crash, a kill) leaves a readable file short of at most that much.
static struct {
    PlatMutex lock;
    volatile int32_t state;   // 0 not looked at, 1 open, -1 off
    FILE *f;
    int format;
    unsigned channels, rate;
    uint64_t data, since_header;
} D;

int audio_dump_on(void) {
    int32_t s = __atomic_load_n(&D.state, __ATOMIC_ACQUIRE);
    if (s) return s > 0;
    static volatile int32_t once;
    if (!plat_xchg32(&once, 1)) {
        plat_mutex_init(&D.lock);
        const char *path = cfg_get("CRAFTED_AUDIO_DUMP");
        if (path) {
            D.f = plat_fopen(path, "wb");
            if (!D.f) rt_log("audio: cannot write the dump %s", path);
            else rt_log("audio: dumping the output to %s", path);
        }
        __atomic_store_n(&D.state, D.f ? 1 : -1, __ATOMIC_RELEASE);
    } else
        while (!__atomic_load_n(&D.state, __ATOMIC_ACQUIRE)) plat_yield();
    return __atomic_load_n(&D.state, __ATOMIC_ACQUIRE) > 0;
}

static void put32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8), p[2] = (uint8_t)(v >> 16), p[3] = (uint8_t)(v >> 24); }
static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8); }

static void write_header(void) {
    uint8_t h[44];
    unsigned bytes = D.format == AUDIO_DUMP_F32 ? 4 : 2;
    uint32_t data = D.data > 0xffffffd0u ? 0xffffffd0u : (uint32_t)D.data;
    memcpy(h, "RIFF", 4), put32(h + 4, 36 + data), memcpy(h + 8, "WAVEfmt ", 8), put32(h + 16, 16);
    put16(h + 20, D.format == AUDIO_DUMP_F32 ? 3 : 1), put16(h + 22, (uint16_t)D.channels), put32(h + 24, D.rate);
    put32(h + 28, D.rate * D.channels * bytes), put16(h + 32, (uint16_t)(D.channels * bytes)), put16(h + 34, (uint16_t)(bytes * 8));
    memcpy(h + 36, "data", 4), put32(h + 40, data);
    long at = ftell(D.f);
    fseek(D.f, 0, SEEK_SET);
    fwrite(h, 1, sizeof h, D.f);
    fseek(D.f, at < (long)sizeof h ? (long)sizeof h : at, SEEK_SET);
    fflush(D.f);
}

void audio_dump_write(const void *samples, uint32_t bytes, int format, unsigned channels, unsigned rate) {
    if (!audio_dump_on() || !bytes) return;
    plat_mutex_lock(&D.lock);
    if (D.f && !D.rate) {   // the first writer sets the format
        D.format = format, D.channels = channels, D.rate = rate;
        write_header();
        rt_log("audio: dump wav t0_ns %llu", (unsigned long long)plat_now_ns());
    }
    if (D.f && D.format == format && D.channels == channels && D.rate == rate) {
        fwrite(samples, 1, bytes, D.f);
        D.data += bytes;
        D.since_header += bytes;
        if (D.since_header >= (uint64_t)D.rate * D.channels * (format == AUDIO_DUMP_F32 ? 4 : 2) / 2) {
            D.since_header = 0;
            write_header();
        }
    }
    plat_mutex_unlock(&D.lock);
}

void audio_dump_finish(void) {
    if (__atomic_load_n(&D.state, __ATOMIC_ACQUIRE) <= 0) return;
    plat_mutex_lock(&D.lock);
    if (D.f && D.rate) write_header();
    plat_mutex_unlock(&D.lock);
}
