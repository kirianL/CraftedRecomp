// HD rumble output: pure C port of RenHDrum's DualSense haptics synthesizer and Bluetooth report packer
// (MIT, Copyright (c) 2026 Three-Dola, commit 546460844ae0c29d702849a2982ef76ad7a3afb0, see
// THIRD_PARTY/renhdrum/UPSTREAM.txt), plus the SDL3 transport: a 4-channel 48 kHz float audio stream for wired
// pads and HID output report 0x32 on a rate-limited worker thread for Bluetooth pads. The caller owns the
// decision of when to attach and route a slot here; every failure returns 0 so standard SDL rumble keeps working.
#include "hd_rumble.h"

#include <math.h>
#include <string.h>

#ifndef HD_RUMBLE_TEST_HARNESS
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>

#include "cfg.h"
#include "host.h"
#include "platform/platform.h"
#endif

#define HD_PI 3.14159265358979323846
#define HD_SIDE_DEFAULT_LOW_HZ 160.0f
#define HD_SIDE_DEFAULT_HIGH_HZ 320.0f
#define HD_SIDE_MIN_HZ 20.0f
#define HD_SIDE_MAX_HZ 1000.0f
#define HD_CRISP_ACCENT_GAIN 1.41f
#define HD_CRISP_DIP_GAIN 0.71f
#define HD_CRISP_ACCENT_SLOTS 2
#define HD_CRISP_DIP_SLOTS 6

static int g_log_count;

int hd_rumble_log_count(void) { return __atomic_load_n(&g_log_count, __ATOMIC_RELAXED); }

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

static HdRumbleValue side_zero(void) {
    HdRumbleValue v = {0.0f, 0.0f, 0.0f, 0.0f};
    return v;
}

static HdRumbleValue side_silent(void) {
    HdRumbleValue v = {0.0f, HD_SIDE_DEFAULT_LOW_HZ, 0.0f, HD_SIDE_DEFAULT_HIGH_HZ};
    return v;
}

// Response curve of the game's amplitude (0..1): amp^0.5, as RenHDrum's curve().
static float synth_curve(float amplitude) {
    if (!(amplitude > 0.0f)) return 0.0f;
    return (float)pow((double)amplitude, 0.5);
}

static HdRumbleValue make_side(const HdRumbleValue *raw) {
    HdRumbleValue out;
    float fl = raw->freq_low, fh = raw->freq_high;
    float al = raw->amp_low, ah = raw->amp_high;
    out.freq_low = fl > 0.0f ? clampf(fl, HD_SIDE_MIN_HZ, HD_SIDE_MAX_HZ) : HD_SIDE_DEFAULT_LOW_HZ;
    out.freq_high = fh > 0.0f ? clampf(fh, HD_SIDE_MIN_HZ, HD_SIDE_MAX_HZ) : HD_SIDE_DEFAULT_HIGH_HZ;
    al = isfinite(al) ? synth_curve(clampf(al, 0.0f, 1.0f)) : 0.0f;
    ah = isfinite(ah) ? synth_curve(clampf(ah, 0.0f, 1.0f)) : 0.0f;
    if (al + ah > 1.0f) {
        float scale = 1.0f / (al + ah);
        al *= scale;
        ah *= scale;
    }
    out.amp_low = al;
    out.amp_high = ah;
    return out;
}

static int crisp_is_silent(const HdRumbleValue *s) {
    return s->amp_low * 65535.0f < 1.0f && s->amp_high * 65535.0f < 1.0f;
}

static float crisp_slot_gain(int slots_since_onset) {
    if (slots_since_onset < 0) return 1.0f;
    if (slots_since_onset < HD_CRISP_ACCENT_SLOTS) return HD_CRISP_ACCENT_GAIN;
    if (slots_since_onset < HD_CRISP_ACCENT_SLOTS + HD_CRISP_DIP_SLOTS) return HD_CRISP_DIP_GAIN;
    return 1.0f;
}

static HdRumbleValue crisp_apply(const HdRumbleValue *s, float gain) {
    if (gain == 1.0f) return *s;
    HdRumbleValue r = *s;
    float blo = s->amp_low * gain, bhi = s->amp_high * gain;
    r.amp_low = blo < 1.0f ? blo : 1.0f;
    r.amp_high = bhi < 1.0f ? bhi : 1.0f;
    if (gain > 1.0f) {
        float gsum = s->amp_low + s->amp_high;
        float limit = gsum > 1.0f ? gsum : 1.0f;
        float sum = r.amp_low + r.amp_high;
        if (sum > limit) {
            float scale = limit / sum;
            r.amp_low *= scale;
            r.amp_high *= scale;
        }
    }
    return r;
}

static HdRumbleValue crisp_shape_slot(int *slots_since_onset, const HdRumbleValue *s) {
    if (crisp_is_silent(s)) {
        *slots_since_onset = -1;
        return *s;
    }
    if (*slots_since_onset < 0) *slots_since_onset = 0;
    float gain = crisp_slot_gain(*slots_since_onset);
    if (*slots_since_onset < HD_CRISP_ACCENT_SLOTS + HD_CRISP_DIP_SLOTS) (*slots_since_onset)++;
    return crisp_apply(s, gain);
}

static HdRumbleValue crisp_side(int *slots_since_onset, const HdRumbleValue *raw) {
    HdRumbleValue shaped = crisp_shape_slot(slots_since_onset, raw);
    return make_side(&shaped);
}

void hd_rumble_synth_init(HdRumbleSynth *s, int crisp_notes) {
    if (!s) return;
    memset(s, 0, sizeof *s);
    s->gain = HD_RUMBLE_OUTPUT_CEILING;
    s->crisp_notes = crisp_notes ? 1 : 0;
    s->smoothing = (float)(1.0 - exp(-1000.0 / ((double)HD_RUMBLE_SAMPLE_RATE * HD_RUMBLE_SMOOTHING_MS)));
    s->crisp_l = -1;
    s->crisp_r = -1;
    s->voice_l.freq_low = HD_SIDE_DEFAULT_LOW_HZ;
    s->voice_l.freq_high = HD_SIDE_DEFAULT_HIGH_HZ;
    s->voice_r.freq_low = HD_SIDE_DEFAULT_LOW_HZ;
    s->voice_r.freq_high = HD_SIDE_DEFAULT_HIGH_HZ;
}

void hd_rumble_synth_reset(HdRumbleSynth *s) {
    if (!s) return;
    int crisp = s->crisp_notes;
    hd_rumble_synth_init(s, crisp);
}

void hd_rumble_synth_set_target(HdRumbleSynth *s, const HdRumbleValue *left, const HdRumbleValue *right,
                                float intensity_0_1) {
    if (!s) return;
    HdRumbleValue raw_l = left ? *left : side_zero();
    HdRumbleValue raw_r = right ? *right : side_zero();
    float inten = isfinite(intensity_0_1) ? clampf(intensity_0_1, 0.0f, 1.0f) : 0.0f;
    s->gain = HD_RUMBLE_OUTPUT_CEILING * inten;
    HdRumbleValue sl = make_side(&raw_l);
    HdRumbleValue sr = make_side(&raw_r);
    s->latest_l = sl;
    s->latest_r = sr;
    s->latest_raw_l = raw_l;
    s->latest_raw_r = raw_r;
    s->target_l = sl;
    s->target_r = sr;
    s->raw_l = raw_l;
    s->raw_r = raw_r;
    s->frames_since_set = 0;
}

static void synth_start_slot(HdRumbleSynth *s) {
    if (s->frames_since_set > UINT32_MAX - HD_RUMBLE_SLOT_FRAMES) s->frames_since_set = UINT32_MAX;
    else s->frames_since_set += HD_RUMBLE_SLOT_FRAMES;
    if (s->frames_since_set >= HD_RUMBLE_WATCHDOG_FRAMES) {
        HdRumbleValue silent = side_silent();
        HdRumbleValue zero = side_zero();
        s->target_l = silent;
        s->target_r = silent;
        s->latest_l = silent;
        s->latest_r = silent;
        s->raw_l = zero;
        s->raw_r = zero;
        s->latest_raw_l = zero;
        s->latest_raw_r = zero;
    }
    if (s->crisp_notes) {
        s->slot_l = crisp_side(&s->crisp_l, &s->raw_l);
        s->slot_r = crisp_side(&s->crisp_r, &s->raw_r);
    } else {
        s->crisp_l = -1;
        s->crisp_r = -1;
        s->slot_l = s->target_l;
        s->slot_r = s->target_r;
    }
    s->target_l = s->latest_l;
    s->target_r = s->latest_r;
    s->raw_l = s->latest_raw_l;
    s->raw_r = s->latest_raw_r;
    s->slot_frames_left = HD_RUMBLE_SLOT_FRAMES;
}

static float synth_next_sample(HdRumbleVoice *v, const HdRumbleValue *t, float gain, float k) {
    v->amp_low += (t->amp_low - v->amp_low) * k;
    v->amp_high += (t->amp_high - v->amp_high) * k;
    v->freq_low += (t->freq_low - v->freq_low) * k;
    v->freq_high += (t->freq_high - v->freq_high) * k;
    v->phase_low += (double)v->freq_low / (double)HD_RUMBLE_SAMPLE_RATE;
    v->phase_high += (double)v->freq_high / (double)HD_RUMBLE_SAMPLE_RATE;
    if (v->phase_low >= 1.0) v->phase_low -= 1.0;
    if (v->phase_high >= 1.0) v->phase_high -= 1.0;
    double low_val = (double)v->amp_low * sin(2.0 * HD_PI * v->phase_low);
    double val = low_val + (double)v->amp_high * sin(2.0 * HD_PI * v->phase_high);
    if (val > 1.0) val = 1.0;
    else if (val < -1.0) val = -1.0;
    return (float)(val * (double)gain);
}

void hd_rumble_synth_stereo_4ch(HdRumbleSynth *s, float *out_interleaved, int frames) {
    if (!s || !out_interleaved || frames <= 0) return;
    float gain = s->gain;
    float k = s->smoothing;
    for (int f = 0; f < frames; f++) {
        if (s->slot_frames_left == 0) synth_start_slot(s);
        s->slot_frames_left--;
        float *o = out_interleaved + (size_t)f * HD_RUMBLE_CHANNELS;
        o[0] = 0.0f;
        o[1] = 0.0f;
        o[2] = synth_next_sample(&s->voice_l, &s->slot_l, gain, k);
        o[3] = synth_next_sample(&s->voice_r, &s->slot_r, gain, k);
    }
}

static uint32_t crc32_bt_byte(uint32_t crc, uint8_t b) {
    crc ^= (uint32_t)b;
    for (int i = 0; i < 8; i++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    return crc;
}

uint32_t hd_rumble_crc32_bt(const uint8_t *data, size_t len) {
    if (!data && len) return 0;
    uint32_t crc = 0xFFFFFFFFu;
    crc = crc32_bt_byte(crc, 0xA2u);
    for (size_t i = 0; i < len; i++) crc = crc32_bt_byte(crc, data[i]);
    return ~crc;
}

static uint8_t quantize_s8(float sample) {
    if (!isfinite(sample)) return 0;
    float v = sample * 127.0f;
    if (v >= 127.0f) return (uint8_t)(int8_t)127;
    if (v <= -128.0f) return (uint8_t)(int8_t)-128;
    int iv = (int)roundf(v);
    if (iv > 127) iv = 127;
    if (iv < -128) iv = -128;
    return (uint8_t)(int8_t)iv;
}

static void put_le32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

int hd_rumble_pack_bt_0x32(uint8_t *out, const float *pcm_4ch, int frames, uint8_t seq, uint8_t counter) {
    if (!out || !pcm_4ch || frames != HD_RUMBLE_BT_SOURCE_FRAMES) return -1;
    memset(out, 0, HD_RUMBLE_BT_REPORT_SIZE);
    out[0] = 0x32;
    out[1] = (uint8_t)((seq & 0x0Fu) << 4);
    out[2] = 0x11u | 0x80u;
    out[3] = 7;
    out[4] = 0xFE;
    out[9] = HD_RUMBLE_BT_BUFFER_LENGTH;
    out[10] = counter;
    out[11] = 0x12u | 0x80u;
    out[12] = (uint8_t)(HD_RUMBLE_BT_FRAMES * 2);
    int signal = 0;
    for (int f = 0; f < HD_RUMBLE_BT_FRAMES; f++) {
        for (int side = 0; side < 2; side++) {
            int ch = side == 0 ? HD_RUMBLE_LEFT_CHANNEL : HD_RUMBLE_RIGHT_CHANNEL;
            float sum = 0.0f;
            for (int d = 0; d < HD_RUMBLE_BT_DECIMATION; d++) {
                size_t idx = (size_t)(f * HD_RUMBLE_BT_DECIMATION + d) * HD_RUMBLE_CHANNELS + (size_t)ch;
                sum += pcm_4ch[idx];
            }
            float mean = sum / (float)HD_RUMBLE_BT_DECIMATION;
            uint8_t q = quantize_s8(mean);
            out[HD_RUMBLE_BT_PCM_OFFSET + f * 2 + side] = q;
            if (q != 0) signal = 1;
        }
    }
    uint32_t crc = hd_rumble_crc32_bt(out, HD_RUMBLE_BT_REPORT_SIZE - 4);
    put_le32(out + HD_RUMBLE_BT_REPORT_SIZE - 4, crc);
    return signal;
}

int hd_rumble_pack_bt_0x31(uint8_t *out, uint8_t seq) {
    if (!out) return -1;
    memset(out, 0, HD_RUMBLE_BT31_REPORT_SIZE);
    out[0] = 0x31;
    out[1] = (uint8_t)((seq & 0x0Fu) << 4);
    uint32_t crc = hd_rumble_crc32_bt(out, HD_RUMBLE_BT31_REPORT_SIZE - 4);
    put_le32(out + HD_RUMBLE_BT31_REPORT_SIZE - 4, crc);
    return HD_RUMBLE_BT31_REPORT_SIZE;
}

void hd_rumble_bt_packer_init(HdRumbleBtPacker *p) {
    if (p) memset(p, 0, sizeof *p);
}

int hd_rumble_bt_packer_next(HdRumbleBtPacker *p, uint8_t *out, const float *pcm_4ch, int frames, uint64_t now_ns) {
    if (!p) return -1;
    int signal = hd_rumble_pack_bt_0x32(out, pcm_4ch, frames, p->seq, p->counter);
    if (signal < 0) return signal;
    if (signal) p->last_signal_ns = now_ns;
    p->seq = (uint8_t)((p->seq + 1u) & 0x0Fu);
    p->counter = (uint8_t)(p->counter + 1u);
    return signal;
}

int hd_rumble_bt_keep_sending(int signal, uint64_t now_ns, uint64_t *last_signal_ns) {
    if (!last_signal_ns) return signal ? 1 : 0;
    if (signal) {
        *last_signal_ns = now_ns;
        return 1;
    }
    if (*last_signal_ns == 0) return 0;
    if (now_ns < *last_signal_ns) return 1;
    return (now_ns - *last_signal_ns) < HD_RUMBLE_BT_IDLE_NS ? 1 : 0;
}

uint64_t hd_rumble_bt_period_ns(void) { return HD_RUMBLE_BT_PERIOD_NS; }

int hd_rumble_supported_dualsense(uint16_t vendor_id, uint16_t product_id) {
    return vendor_id == 0x054Cu && (product_id == 0x0CE6u || product_id == 0x0DF2u);
}

static int char_lower(char c) {
    return (c >= 'A' && c <= 'Z') ? (int)(c - 'A' + 'a') : (int)c;
}

static int contains_ci(const char *haystack, const char *needle) {
    if (!haystack || !needle || !*needle) return 0;
    for (const char *h = haystack; *h; h++) {
        const char *a = h;
        const char *b = needle;
        while (*a && *b && char_lower(*a) == char_lower(*b)) {
            a++;
            b++;
        }
        if (!*b) return 1;
    }
    return 0;
}

int hd_rumble_match_audio_endpoint(const char *name, int channels, int freq, int is_primary) {
    if (!name || !*name || is_primary) return 0;
    if (channels < HD_RUMBLE_CHANNELS || freq != HD_RUMBLE_SAMPLE_RATE) return 0;
    if (contains_ci(name, "xbox")) return 0;
    return contains_ci(name, "dualsense") || contains_ci(name, "wireless controller");
}

#ifdef HD_RUMBLE_TEST_HARNESS
// The harness is built without SDL, cfg or the platform layer: transport calls take the safe fallback path.
static int g_test_attach_logged[HD_RUMBLE_SLOTS];

void hd_rumble_init(void) {}
void hd_rumble_shutdown(void) {}

int hd_rumble_attach(int slot, uint32_t sdl_instance_id, uint16_t vendor_id, uint16_t product_id, int is_dualsense) {
    (void)sdl_instance_id;
    if (slot < 0 || slot >= HD_RUMBLE_SLOTS) return 0;
    if (!is_dualsense || !hd_rumble_supported_dualsense(vendor_id, product_id)) return 0;
    if (!g_test_attach_logged[slot]) {
        g_test_attach_logged[slot] = 1;
        __atomic_add_fetch(&g_log_count, 1, __ATOMIC_RELAXED);
    }
    return 0;
}

void hd_rumble_detach(int slot) { (void)slot; }
int hd_rumble_active(int slot) { (void)slot; return 0; }

int hd_rumble_send(int slot, const HdRumbleValue *left, const HdRumbleValue *right, float intensity_0_1) {
    (void)slot;
    (void)left;
    (void)right;
    (void)intensity_0_1;
    return 0;
}

void hd_rumble_stop(int slot) { (void)slot; }
void hd_rumble_stop_all(void) {}

#else

#define HD_MAX_PATH 512
#define HD_BT_FAIL_LIMIT 50

enum {
    HD_TRANSPORT_NONE = 0,
    HD_TRANSPORT_USB = 1,
    HD_TRANSPORT_BT = 2,
    HD_TRANSPORT_USB_PENDING = 3
};

enum {
    HD_FAIL_NONE = 0,
    HD_FAIL_USB_BUSY = 1,
    HD_FAIL_USB_NONE = 2,
    HD_FAIL_USB_OPEN = 3,
    HD_FAIL_BT_BUSY = 4,
    HD_FAIL_BT_NONE = 5,
    HD_FAIL_BT_OPEN = 6,
    HD_FAIL_THREAD = 7,
};

typedef struct HdSlot {
    PlatMutex lock;
    PlatCond cv;
    volatile int32_t active;
    volatile int32_t bt_exited;
    volatile int32_t bt_fail_logged;
    volatile int32_t retry_exited;
    int in_use;
    int transport;
    uint32_t instance_id;
    int fail_code;
    char hid_path[HD_MAX_PATH];
    HdRumbleSynth synth;
    HdRumbleBtPacker bt;
    int bt_wake;
    int bt_resync;
    int bt_stop;
    PlatThread *bt_thread;
    int retry_stop;
    int retry_active;
    PlatThread *retry_thread;
    SDL_AudioStream *stream;
    SDL_AudioDeviceID audio_dev;
    SDL_hid_device *hid;
} HdSlot;

static HdSlot g_slots[HD_RUMBLE_SLOTS];
static PlatMutex g_lock = PLAT_MUTEX_INIT;
static int g_inited;
static int g_usb_slot = -1;
static int g_audio_owned;
static int g_hid_inited;

static int str_eq_ci(const char *a, const char *b) {
    if (!a || !b) return 0;
    while (*a && *b) {
        if (char_lower(*a) != char_lower(*b)) return 0;
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

static int path_in_use(const char *path, int ignore_slot) {
    for (int i = 0; i < HD_RUMBLE_SLOTS; i++) {
        if (i == ignore_slot) continue;
        if (g_slots[i].in_use && g_slots[i].hid_path[0] && strcmp(g_slots[i].hid_path, path) == 0) return 1;
    }
    return 0;
}

static void log_fail_locked(int slot, int code, const char *msg) {
    HdSlot *s = &g_slots[slot];
    if (s->fail_code == code) return;
    s->fail_code = code;
    __atomic_add_fetch(&g_log_count, 1, __ATOMIC_RELAXED);
    rt_log("hd_rumble: slot %d %s, using standard rumble", slot, msg);
}

void hd_rumble_init(void) {
    plat_mutex_lock(&g_lock);
    if (!g_inited) {
        for (int i = 0; i < HD_RUMBLE_SLOTS; i++) {
            HdSlot *s = &g_slots[i];
            plat_mutex_init(&s->lock);
            plat_cond_init(&s->cv);
            s->active = 0;
            s->bt_exited = 0;
            s->bt_fail_logged = 0;
            s->retry_exited = 0;
            s->in_use = 0;
            s->transport = HD_TRANSPORT_NONE;
            s->instance_id = 0;
            s->fail_code = 0;
            s->hid_path[0] = '\0';
            s->bt_wake = s->bt_resync = s->bt_stop = 0;
            s->bt_thread = NULL;
            s->retry_stop = s->retry_active = 0;
            s->retry_thread = NULL;
            s->stream = NULL;
            s->audio_dev = 0;
            s->hid = NULL;
            hd_rumble_synth_init(&s->synth, 0);
            hd_rumble_bt_packer_init(&s->bt);
        }
        g_usb_slot = -1;
        g_audio_owned = 0;
        g_hid_inited = 0;
        g_inited = 1;
    }
    plat_mutex_unlock(&g_lock);
}

// Closes one slot; called with g_lock held. Returns 1 when fully closed, 0 when a Bluetooth write is still stuck
// (the slot stays marked in use with its HID handle open so it is never reused under a live worker).
static int slot_close_locked(int idx) {
    HdSlot *s = &g_slots[idx];
    int had_thread = s->bt_thread != NULL;
    plat_mutex_lock(&s->lock);
    int transport = s->transport;
    __atomic_store_n(&s->active, 0, __ATOMIC_RELEASE);
    s->bt_stop = 1;
    s->bt_wake = 1;
    s->retry_stop = 1;
    s->retry_active = 0;
    plat_cond_broadcast(&s->cv);
    SDL_AudioStream *stream = s->stream;
    s->stream = NULL;
    plat_mutex_unlock(&s->lock);

    if (s->retry_thread) {
        if (!plat_thread_join_ns(s->retry_thread, 2000000000ULL)) {
            if (stream) SDL_DestroyAudioStream(stream);
            s->in_use = 1;
            return 0;
        }
        s->retry_thread = NULL;
    }
    if (s->bt_thread) {
        if (!plat_thread_join_ns(s->bt_thread, 2000000000ULL)) {
            if (had_thread && g_hid_inited) {
                // Still blocked in a write: leave the slot and its HID handle alone until shutdown or next attach.
                rt_log("hd_rumble: slot %d Bluetooth writer did not stop, leaving the slot idle", idx);
            }
            if (transport == HD_TRANSPORT_USB && g_usb_slot == idx) g_usb_slot = -1;
            if (stream) SDL_DestroyAudioStream(stream);
            s->in_use = 1;
            return 0;
        }
        s->bt_thread = NULL;
    }
    SDL_hid_device *hid = s->hid;
    s->hid = NULL;
    if (stream) SDL_DestroyAudioStream(stream);
    if (hid) SDL_hid_close(hid);
    if (transport == HD_TRANSPORT_USB && g_usb_slot == idx) g_usb_slot = -1;

    plat_mutex_lock(&s->lock);
    s->transport = HD_TRANSPORT_NONE;
    s->instance_id = 0;
    s->hid_path[0] = '\0';
    s->bt_wake = s->bt_resync = s->bt_stop = 0;
    s->retry_stop = s->retry_active = 0;
    s->audio_dev = 0;
    s->bt_exited = 0;
    s->bt_fail_logged = 0;
    s->retry_exited = 0;
    s->fail_code = 0;
    hd_rumble_synth_init(&s->synth, 0);
    hd_rumble_bt_packer_init(&s->bt);
    plat_mutex_unlock(&s->lock);
    s->in_use = 0;
    return 1;
}

void hd_rumble_shutdown(void) {
    plat_mutex_lock(&g_lock);
    if (g_inited) {
        int zombies = 0;
        for (int i = 0; i < HD_RUMBLE_SLOTS; i++) {
            if (!slot_close_locked(i)) zombies++;
        }
        if (g_audio_owned) {
            SDL_QuitSubSystem(SDL_INIT_AUDIO);
            g_audio_owned = 0;
        }
        if (g_hid_inited && !zombies) {
            SDL_hid_exit();
            g_hid_inited = 0;
        }
    }
    plat_mutex_unlock(&g_lock);
}

static void SDLCALL on_audio_get(void *ud, SDL_AudioStream *stream, int additional, int total) {
    (void)total;
    if (additional <= 0) return;
    HdSlot *s = (HdSlot *)ud;
    float chunk[HD_RUMBLE_SLOT_FRAMES * HD_RUMBLE_CHANNELS];
    int frames = additional / (int)(HD_RUMBLE_CHANNELS * sizeof(float));
    while (frames > 0) {
        int n = frames > HD_RUMBLE_SLOT_FRAMES ? HD_RUMBLE_SLOT_FRAMES : frames;
        plat_mutex_lock(&s->lock);
        if (__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) && s->transport == HD_TRANSPORT_USB) {
            hd_rumble_synth_stereo_4ch(&s->synth, chunk, n);
        } else {
            memset(chunk, 0, (size_t)n * HD_RUMBLE_CHANNELS * sizeof(float));
        }
        plat_mutex_unlock(&s->lock);
        if (!SDL_PutAudioStreamData(stream, chunk, n * (int)(HD_RUMBLE_CHANNELS * sizeof(float)))) break;
        frames -= n;
    }
}

static int open_usb_locked(int slot, uint32_t instance_id, int *fail_code) {
    *fail_code = HD_FAIL_USB_NONE;
    if (g_usb_slot >= 0) {
        *fail_code = HD_FAIL_USB_BUSY;
        return 0;
    }
    if (!SDL_WasInit(SDL_INIT_AUDIO)) {
        if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) return 0;
        g_audio_owned = 1;
    }
    int count = 0;
    SDL_AudioDeviceID *devs = SDL_GetAudioPlaybackDevices(&count);
    if (!devs || count <= 0) {
        if (devs) SDL_free(devs);
        return 0;
    }
    char default_name[256];
    default_name[0] = '\0';
    const char *def = SDL_GetAudioDeviceName(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK);
    if (def) snprintf(default_name, sizeof default_name, "%s", def);
    int configured = 0;
    const char *outv = cfg_start_value("CRAFTED_OUTPUT_DEVICE");
    if (outv) configured = atoi(outv);

    SDL_AudioDeviceID pick = 0;
    for (int i = 0; i < count; i++) {
        const char *name = SDL_GetAudioDeviceName(devs[i]);
        if (!name) continue;
        SDL_AudioSpec dspec;
        SDL_zero(dspec);
        if (!SDL_GetAudioDeviceFormat(devs[i], &dspec, NULL)) continue;
        int primary = (default_name[0] && str_eq_ci(name, default_name)) || (configured > 0 && i == configured - 1);
        if (!hd_rumble_match_audio_endpoint(name, dspec.channels, dspec.freq, primary)) continue;
        pick = devs[i];
        break;
    }
    SDL_free(devs);
    if (!pick) return 0;

    SDL_AudioSpec want;
    SDL_zero(want);
    want.format = SDL_AUDIO_F32;
    want.channels = HD_RUMBLE_CHANNELS;
    want.freq = HD_RUMBLE_SAMPLE_RATE;
    SDL_AudioStream *stream = SDL_OpenAudioDeviceStream(pick, &want, on_audio_get, &g_slots[slot]);
    if (!stream) {
        *fail_code = HD_FAIL_USB_OPEN;
        return 0;
    }
    HdSlot *s = &g_slots[slot];
    plat_mutex_lock(&s->lock);
    int prev_transport = s->transport;
    uint32_t prev_instance = s->instance_id;
    hd_rumble_synth_init(&s->synth, 0);
    s->transport = HD_TRANSPORT_USB;
    s->instance_id = instance_id;
    s->stream = stream;
    s->audio_dev = pick;
    s->hid = NULL;
    s->bt_stop = 0;
    s->bt_wake = 0;
    s->bt_resync = 0;
    plat_mutex_unlock(&s->lock);
    g_usb_slot = slot;
    if (!SDL_ResumeAudioStreamDevice(stream)) {
        plat_mutex_lock(&s->lock);
        s->stream = NULL;
        s->transport = prev_transport;
        s->instance_id = prev_instance;
        s->audio_dev = 0;
        s->bt_exited = 0;
        plat_mutex_unlock(&s->lock);
        SDL_DestroyAudioStream(stream);
        g_usb_slot = -1;
        *fail_code = HD_FAIL_USB_OPEN;
        return 0;
    }
    s->in_use = 1;
    __atomic_store_n(&s->bt_exited, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&s->active, 1, __ATOMIC_RELEASE);
    return 1;
}

// Wired DualSense: the USB audio endpoint can appear a second or two after the HID gamepad. The slot stays
// pending (active 0, so callers keep standard rumble) and this thread retries the audio open for about 8 s.
static void usb_retry_worker(void *arg) {
    HdSlot *s = (HdSlot *)arg;
    int idx = (int)(s - g_slots);
    for (int attempt = 0; attempt < 32; attempt++) {
        plat_mutex_lock(&s->lock);
        if (s->retry_stop || !s->retry_active) {
            plat_mutex_unlock(&s->lock);
            break;
        }
        plat_cond_wait_ns(&s->cv, &s->lock, 250000000ULL);
        int stop = s->retry_stop || !s->retry_active;
        uint32_t inst = s->instance_id;
        plat_mutex_unlock(&s->lock);
        if (stop) break;
        if (!plat_mutex_trylock(&g_lock)) {
            plat_sleep_ms(20);
            continue;
        }
        int still = g_inited && s->in_use && s->transport == HD_TRANSPORT_USB_PENDING &&
                    s->instance_id == inst && !__atomic_load_n(&s->active, __ATOMIC_ACQUIRE);
        int ok = 0;
        if (still) {
            int fail = 0;
            ok = open_usb_locked(idx, inst, &fail);
        }
        if (ok) {
            s->fail_code = HD_FAIL_NONE;
            __atomic_add_fetch(&g_log_count, 1, __ATOMIC_RELAXED);
            rt_log("hd_rumble: slot %d DualSense USB 4 channel audio ready", idx);
        }
        plat_mutex_unlock(&g_lock);
        if (ok) break;
        if (!still) break;
    }
    plat_mutex_lock(&s->lock);
    s->retry_active = 0;
    plat_mutex_unlock(&s->lock);
    __atomic_store_n(&s->retry_exited, 1, __ATOMIC_RELEASE);
}

static void bt_worker(void *arg) {
    HdSlot *s = (HdSlot *)arg;
    float pcm[HD_RUMBLE_BT_SOURCE_FRAMES * HD_RUMBLE_CHANNELS];
    uint8_t report[HD_RUMBLE_BT_REPORT_SIZE];
    uint64_t next_ns = plat_now_ns();
    int fails = 0;
    for (;;) {
        plat_mutex_lock(&s->lock);
        while (!s->bt_stop && !s->bt_wake) {
            plat_cond_wait(&s->cv, &s->lock);
        }
        if (s->bt_stop) {
            plat_mutex_unlock(&s->lock);
            break;
        }
        if (s->bt_resync) {
            next_ns = plat_now_ns();
            s->bt_resync = 0;
        }
        hd_rumble_synth_stereo_4ch(&s->synth, pcm, HD_RUMBLE_BT_SOURCE_FRAMES);
        uint64_t now = plat_now_ns();
        int signal = hd_rumble_bt_packer_next(&s->bt, report, pcm, HD_RUMBLE_BT_SOURCE_FRAMES, now);
        int keep = hd_rumble_bt_keep_sending(signal, now, &s->bt.last_signal_ns);
        if (!keep) s->bt_wake = 0;
        plat_mutex_unlock(&s->lock);
        if (signal < 0) break;

        SDL_hid_device *hid = s->hid;
        int wr = hid ? SDL_hid_write(hid, report, sizeof report) : -1;
        if (wr < 0) {
            fails++;
            if (fails >= HD_BT_FAIL_LIMIT) {
                __atomic_store_n(&s->active, 0, __ATOMIC_RELEASE);
                if (__atomic_exchange_n(&s->bt_fail_logged, 1, __ATOMIC_ACQ_REL) == 0) {
                    __atomic_add_fetch(&g_log_count, 1, __ATOMIC_RELAXED);
                    rt_log("hd_rumble: Bluetooth writes failed, slot falls back to standard rumble");
                }
                break;
            }
        } else {
            fails = 0;
        }

        uint64_t after = plat_now_ns();
        next_ns += HD_RUMBLE_BT_PERIOD_NS;
        if (next_ns <= after) next_ns = after + HD_RUMBLE_BT_PERIOD_NS;
        plat_mutex_lock(&s->lock);
        while (!s->bt_stop && s->bt_wake) {
            uint64_t t = plat_now_ns();
            if (t >= next_ns) break;
            plat_cond_wait_ns(&s->cv, &s->lock, next_ns - t);
        }
        if (s->bt_stop) {
            plat_mutex_unlock(&s->lock);
            break;
        }
        if (!s->bt_wake) next_ns = plat_now_ns();
        plat_mutex_unlock(&s->lock);
    }
    __atomic_store_n(&s->bt_exited, 1, __ATOMIC_RELEASE);
}

static int open_bt_locked(int slot, uint32_t instance_id, uint16_t vendor_id, uint16_t product_id, int allow_unknown_bus,
                          int *fail_code) {
    *fail_code = HD_FAIL_BT_NONE;
    HdSlot *s = &g_slots[slot];
    const char *path_hint = NULL;
    if (SDL_WasInit(SDL_INIT_GAMEPAD)) path_hint = SDL_GetGamepadPathForID((SDL_JoystickID)instance_id);
    if (!g_hid_inited) {
        if (SDL_hid_init() < 0) return 0;
        g_hid_inited = 1;
    }
    SDL_hid_device_info *devs = SDL_hid_enumerate(vendor_id, product_id);
    const char *pick_path = NULL;
    char path_copy[HD_MAX_PATH];
    path_copy[0] = '\0';
    for (int pass = 0; pass < 3 && !pick_path; pass++) {
        for (SDL_hid_device_info *d = devs; d; d = d->next) {
            if (!d->path || !d->path[0]) continue;
            int bt_bus = d->bus_type == SDL_HID_API_BUS_BLUETOOTH ||
                         (allow_unknown_bus && d->bus_type == SDL_HID_API_BUS_UNKNOWN);
            if (!bt_bus) continue;
            if (pass == 0) {
                if (!path_hint || !path_hint[0] || strcmp(d->path, path_hint) != 0) continue;
            } else if (pass == 1) {
                if (!(d->usage_page == 0x01 && d->usage == 0x05)) continue;
            }
            if (path_in_use(d->path, slot)) continue;
            pick_path = d->path;
            snprintf(path_copy, sizeof path_copy, "%s", pick_path);
            break;
        }
    }
    if (devs) SDL_hid_free_enumeration(devs);
    if (!path_copy[0]) return 0;

    SDL_hid_device *hid = SDL_hid_open_path(path_copy);
    if (!hid) {
        *fail_code = HD_FAIL_BT_OPEN;
        return 0;
    }
    plat_mutex_lock(&s->lock);
    hd_rumble_synth_init(&s->synth, 0);
    hd_rumble_bt_packer_init(&s->bt);
    s->transport = HD_TRANSPORT_BT;
    s->instance_id = instance_id;
    s->hid = hid;
    s->stream = NULL;
    snprintf(s->hid_path, sizeof s->hid_path, "%s", path_copy);
    s->bt_stop = 0;
    s->bt_wake = 0;
    s->bt_resync = 0;
    plat_mutex_unlock(&s->lock);
    s->in_use = 1;
    __atomic_store_n(&s->bt_exited, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&s->bt_fail_logged, 0, __ATOMIC_RELEASE);
    __atomic_store_n(&s->active, 1, __ATOMIC_RELEASE);
    PlatThread *thr = plat_thread_new_ex(bt_worker, s, "hdrum_bt", 128u << 10);
    if (!thr) {
        __atomic_store_n(&s->active, 0, __ATOMIC_RELEASE);
        SDL_hid_close(hid);
        plat_mutex_lock(&s->lock);
        s->hid = NULL;
        s->transport = HD_TRANSPORT_NONE;
        s->hid_path[0] = '\0';
        plat_mutex_unlock(&s->lock);
        s->in_use = 0;
        *fail_code = HD_FAIL_THREAD;
        return 0;
    }
    s->bt_thread = thr;
    return 1;
}

int hd_rumble_attach(int slot, uint32_t sdl_instance_id, uint16_t vendor_id, uint16_t product_id, int is_dualsense) {
    if (slot < 0 || slot >= HD_RUMBLE_SLOTS) return 0;
    hd_rumble_init();
    if (!is_dualsense || !hd_rumble_supported_dualsense(vendor_id, product_id)) return 0;
    plat_mutex_lock(&g_lock);
    HdSlot *s = &g_slots[slot];
    if (s->in_use) {
        if (!__atomic_load_n(&s->active, __ATOMIC_ACQUIRE) &&
            (__atomic_load_n(&s->bt_exited, __ATOMIC_ACQUIRE) ||
             __atomic_load_n(&s->retry_exited, __ATOMIC_ACQUIRE))) {
            slot_close_locked(slot);
        } else {
            int same = __atomic_load_n(&s->active, __ATOMIC_ACQUIRE) && s->instance_id == sdl_instance_id;
            plat_mutex_unlock(&g_lock);
            return same ? 1 : 0;
        }
    }
    int wireless = -1;
    if (SDL_WasInit(SDL_INIT_GAMEPAD)) {
        SDL_Gamepad *gp = SDL_GetGamepadFromID((SDL_JoystickID)sdl_instance_id);
        if (gp) {
            SDL_JoystickConnectionState cs = SDL_GetGamepadConnectionState(gp);
            if (cs == SDL_JOYSTICK_CONNECTION_WIRELESS) wireless = 1;
            else if (cs == SDL_JOYSTICK_CONNECTION_WIRED) wireless = 0;
        }
    }
    int ok = 0, fail = HD_FAIL_NONE;
    if (wireless != 1) ok = open_usb_locked(slot, sdl_instance_id, &fail);
    if (!ok && wireless != 0) {
        fail = HD_FAIL_NONE;
        ok = open_bt_locked(slot, sdl_instance_id, vendor_id, product_id, wireless == 1, &fail);
    }
    if (!ok) {
        if (fail == HD_FAIL_USB_NONE && wireless != 1) {
            plat_mutex_lock(&s->lock);
            hd_rumble_synth_init(&s->synth, 0);
            s->transport = HD_TRANSPORT_USB_PENDING;
            s->instance_id = sdl_instance_id;
            s->retry_stop = 0;
            s->retry_active = 1;
            s->bt_exited = 0;
            plat_mutex_unlock(&s->lock);
            s->in_use = 1;
            __atomic_store_n(&s->retry_exited, 0, __ATOMIC_RELEASE);
            PlatThread *rt = plat_thread_new_ex(usb_retry_worker, s, "hdrum_usb", 128u << 10);
            if (rt) {
                s->retry_thread = rt;
                log_fail_locked(slot, HD_FAIL_USB_NONE, "no 4 channel 48 kHz USB audio endpoint yet, retrying");
            } else {
                plat_mutex_lock(&s->lock);
                s->transport = HD_TRANSPORT_NONE;
                s->instance_id = 0;
                s->retry_active = 0;
                plat_mutex_unlock(&s->lock);
                s->in_use = 0;
                log_fail_locked(slot, HD_FAIL_THREAD, "USB audio retry thread failed");
            }
            plat_mutex_unlock(&g_lock);
            return 0;
        }
        const char *why = fail == HD_FAIL_USB_BUSY ? "USB audio already owned by another DualSense"
                        : fail == HD_FAIL_USB_OPEN ? "USB audio stream open failed"
                        : fail == HD_FAIL_USB_NONE ? "no 4 channel 48 kHz USB audio endpoint yet"
                        : fail == HD_FAIL_BT_BUSY ? "Bluetooth HID path already in use"
                        : fail == HD_FAIL_BT_OPEN ? "Bluetooth HID open failed"
                        : fail == HD_FAIL_THREAD ? "Bluetooth worker thread failed"
                                                : "no Bluetooth DualSense HID interface";
        log_fail_locked(slot, fail ? fail : 1, why);
        plat_mutex_unlock(&g_lock);
        return 0;
    }
    s->fail_code = HD_FAIL_NONE;
    __atomic_add_fetch(&g_log_count, 1, __ATOMIC_RELAXED);
    rt_log("hd_rumble: slot %d DualSense %s HD haptics active", slot,
           s->transport == HD_TRANSPORT_USB ? "USB 4 channel audio" : "Bluetooth report 0x32");
    plat_mutex_unlock(&g_lock);
    return 1;
}

void hd_rumble_detach(int slot) {
    if (slot < 0 || slot >= HD_RUMBLE_SLOTS) return;
    plat_mutex_lock(&g_lock);
    if (g_inited) slot_close_locked(slot);
    plat_mutex_unlock(&g_lock);
}

int hd_rumble_active(int slot) {
    if (slot < 0 || slot >= HD_RUMBLE_SLOTS) return 0;
    return __atomic_load_n(&g_slots[slot].active, __ATOMIC_ACQUIRE) != 0;
}

int hd_rumble_send(int slot, const HdRumbleValue *left, const HdRumbleValue *right, float intensity_0_1) {
    if (slot < 0 || slot >= HD_RUMBLE_SLOTS || !left || !right) return 0;
    HdSlot *s = &g_slots[slot];
    if (!__atomic_load_n(&s->active, __ATOMIC_ACQUIRE)) return 0;
    plat_mutex_lock(&s->lock);
    if (!__atomic_load_n(&s->active, __ATOMIC_ACQUIRE)) {
        plat_mutex_unlock(&s->lock);
        return 0;
    }
    hd_rumble_synth_set_target(&s->synth, left, right, intensity_0_1);
    if (s->transport == HD_TRANSPORT_BT) {
        int nonzero = left->amp_low > 0.0f || left->amp_high > 0.0f || right->amp_low > 0.0f ||
                      right->amp_high > 0.0f;
        if (nonzero && !s->bt_wake) {
            s->bt_wake = 1;
            s->bt_resync = 1;
        }
        plat_cond_broadcast(&s->cv);
    }
    plat_mutex_unlock(&s->lock);
    return 1;
}

void hd_rumble_stop(int slot) {
    if (slot < 0 || slot >= HD_RUMBLE_SLOTS) return;
    HdSlot *s = &g_slots[slot];
    plat_mutex_lock(&s->lock);
    hd_rumble_synth_reset(&s->synth);
    if (s->transport == HD_TRANSPORT_BT && __atomic_load_n(&s->active, __ATOMIC_ACQUIRE)) {
        if (!s->bt_wake) {
            s->bt_wake = 1;
            s->bt_resync = 1;
        }
        plat_cond_broadcast(&s->cv);
    }
    plat_mutex_unlock(&s->lock);
}

void hd_rumble_stop_all(void) {
    for (int i = 0; i < HD_RUMBLE_SLOTS; i++) hd_rumble_stop(i);
}

#endif
