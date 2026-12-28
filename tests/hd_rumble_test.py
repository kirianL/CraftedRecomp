"""Tests runtime/hd_rumble.c: pure C harness compiled with -DHD_RUMBLE_TEST_HARNESS.

Checks the RenHDrum port against the upstream golden DualSense waveforms, the DualSense 4-channel 48 kHz
buffer layout, Bluetooth report 0x32 and 0x31 packing and CRCs, endpoint matching and safe fallback without
a device or SDL transport. Also compiles the normal runtime build of runtime/hd_rumble.c with -Wall -Wextra.
"""
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
GOLDEN = ROOT / "THIRD_PARTY" / "renhdrum" / "tests" / "golden"

HARNESS = r"""
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "hd_rumble.h"

static int g_checks;
static int g_failures;

#define CHECK(cond, ...) do { \
    g_checks++; \
    if (!(cond)) { \
        g_failures++; \
        printf("FAIL %s:%d: ", __FILE__, __LINE__); \
        printf(__VA_ARGS__); \
        printf("\n"); \
    } \
} while (0)

static uint32_t get_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void test_crc_and_bt_reports(void) {
    static float zero[HD_RUMBLE_BT_SOURCE_FRAMES * HD_RUMBLE_CHANNELS];
    static float half[HD_RUMBLE_BT_SOURCE_FRAMES * HD_RUMBLE_CHANNELS];
    static float neg[HD_RUMBLE_BT_SOURCE_FRAMES * HD_RUMBLE_CHANNELS];
    size_t n = sizeof zero / sizeof zero[0];
    for (size_t i = 0; i < n; i++) {
        half[i] = 0.5f;
        neg[i] = -0.5f;
    }
    uint32_t seed_crc = hd_rumble_crc32_bt(NULL, 0);
    CHECK(seed_crc == 0xEADA2D49u, "crc of the 0xA2 seed byte: %08x", seed_crc);

    uint8_t r[HD_RUMBLE_BT_REPORT_SIZE];
    CHECK(hd_rumble_pack_bt_0x32(r, zero, HD_RUMBLE_BT_SOURCE_FRAMES, 0, 0) == 0, "silent 0x32 report must have no signal");
    CHECK(r[0] == 0x32, "report id %02x", r[0]);
    CHECK(r[1] == 0x00, "seq byte %02x", r[1]);
    CHECK(r[2] == 0x91 && r[3] == 7, "packet 0x11 header %02x %02x", r[2], r[3]);
    CHECK(r[4] == 0xFE, "mic state %02x", r[4]);
    CHECK(r[5] == 0 && r[6] == 0 && r[7] == 0 && r[8] == 0, "reserved bytes");
    CHECK(r[9] == HD_RUMBLE_BT_BUFFER_LENGTH, "buffer length %02x", r[9]);
    CHECK(r[10] == 0, "counter %02x", r[10]);
    CHECK(r[11] == 0x92 && r[12] == 64, "packet 0x12 header %02x %02x", r[11], r[12]);
    int nonzero = 0;
    for (int i = 13; i < 138; i++) if (r[i] != 0) nonzero = 1;
    CHECK(!nonzero, "silent report PCM/padding must be zero");
    uint32_t crc = get_le32(r + 138);
    CHECK(crc == 0x26E20C96u, "silent 0x32 crc %08x", crc);
    CHECK(crc == hd_rumble_crc32_bt(r, 138), "0x32 crc covers bytes 0..137 with 0xA2 seed");

    CHECK(hd_rumble_pack_bt_0x32(r, half, HD_RUMBLE_BT_SOURCE_FRAMES, 5, 0xAB) == 1, "half scale report has signal");
    CHECK(r[1] == 0x50, "seq 5 -> %02x", r[1]);
    CHECK(r[10] == 0xAB, "counter %02x", r[10]);
    int all64 = 1, all_neg64 = 1;
    for (int i = 13; i < 77; i++) {
        if ((int8_t)r[i] != 64) all64 = 0;
    }
    CHECK(all64, "0.5 mean must quantize to s8 64 (half away from zero)");
    CHECK(get_le32(r + 138) == hd_rumble_crc32_bt(r, 138), "nonzero 0x32 crc");
    uint32_t good_crc = get_le32(r + 138);
    r[13] ^= 1;
    CHECK(hd_rumble_crc32_bt(r, 138) != good_crc, "crc must cover the PCM bytes");

    CHECK(hd_rumble_pack_bt_0x32(r, neg, HD_RUMBLE_BT_SOURCE_FRAMES, 15, 0xFF) == 1, "negative report has signal");
    CHECK(r[1] == 0xF0 && r[10] == 0xFF, "seq/counter max values");
    for (int i = 13; i < 77; i++) if ((int8_t)r[i] != -64) all_neg64 = 0;
    CHECK(all_neg64, "-0.5 mean must quantize to s8 -64");
    CHECK(get_le32(r + 138) == hd_rumble_crc32_bt(r, 138), "negative report crc");

    CHECK(hd_rumble_pack_bt_0x32(r, zero, 511, 0, 0) == -1, "short block rejected");
    CHECK(hd_rumble_pack_bt_0x32(NULL, zero, 512, 0, 0) == -1, "null out rejected");
    CHECK(hd_rumble_pack_bt_0x32(r, NULL, 512, 0, 0) == -1, "null pcm rejected");

    uint8_t r31[HD_RUMBLE_BT31_REPORT_SIZE];
    CHECK(hd_rumble_pack_bt_0x31(r31, 0) == 78, "0x31 size 78");
    CHECK(r31[0] == 0x31 && r31[1] == 0x00, "0x31 header");
    crc = get_le32(r31 + 74);
    CHECK(crc == 0xC30E1F7Bu, "silent 0x31 crc %08x", crc);
    CHECK(crc == hd_rumble_crc32_bt(r31, 74), "0x31 crc covers bytes 0..73");
    CHECK(hd_rumble_pack_bt_0x31(r31, 9) == 78 && r31[1] == 0x90, "0x31 seq nibble");
    CHECK(get_le32(r31 + 74) == hd_rumble_crc32_bt(r31, 74), "0x31 nonzero seq crc");
    CHECK(hd_rumble_pack_bt_0x31(NULL, 0) == -1, "0x31 null rejected");

    HdRumbleBtPacker pk;
    hd_rumble_bt_packer_init(&pk);
    int seq_ok = 1, ctr_ok = 1;
    for (int k = 0; k < 17; k++) {
        int sig = hd_rumble_bt_packer_next(&pk, r, zero, HD_RUMBLE_BT_SOURCE_FRAMES, 1000ULL + (uint64_t)k);
        if (sig != 0) seq_ok = 0;
        if (r[1] != (uint8_t)((k % 16) << 4)) seq_ok = 0;
        if (r[10] != (uint8_t)k) ctr_ok = 0;
    }
    CHECK(seq_ok, "packer sequence nibble advances and wraps at 16");
    CHECK(ctr_ok, "packer counter advances and wraps at 256");
    CHECK(pk.seq == 1 && pk.counter == 17 && pk.last_signal_ns == 0, "packer state after silent blocks");

    HdRumbleSynth s;
    hd_rumble_synth_init(&s, 0);
    HdRumbleValue lv = {1.0f, 160.0f, 1.0f, 320.0f};
    HdRumbleValue rv = {1.0f, 160.0f, 1.0f, 320.0f};
    hd_rumble_synth_set_target(&s, &lv, &rv, 1.0f);
    HdRumbleBtPacker pp;
    hd_rumble_bt_packer_init(&pp);
    float pcm[HD_RUMBLE_BT_SOURCE_FRAMES * HD_RUMBLE_CHANNELS];
    int had_signal = 0, max_sample = 0;
    for (int k = 0; k < 20; k++) {
        hd_rumble_synth_stereo_4ch(&s, pcm, HD_RUMBLE_BT_SOURCE_FRAMES);
        uint64_t now = 5000000ULL + (uint64_t)k * 10666666ULL;
        int sig = hd_rumble_bt_packer_next(&pp, r, pcm, HD_RUMBLE_BT_SOURCE_FRAMES, now);
        CHECK(sig >= 0, "packer synth block valid");
        if (sig) {
            had_signal = 1;
            CHECK(pp.last_signal_ns == now, "last signal timestamp");
        }
        for (int i = 13; i < 77; i++) {
            int v = (int)(int8_t)r[i];
            if (v < 0) v = -v;
            if (v > max_sample) max_sample = v;
        }
        CHECK(get_le32(r + 138) == hd_rumble_crc32_bt(r, 138), "synth 0x32 crc report %d", k);
    }
    CHECK(had_signal, "synthesized block must produce Bluetooth signal");
    CHECK(max_sample > 0 && max_sample <= 102, "Bluetooth s8 sample ceiling, got %d", max_sample);
}

static void test_bt_pacing(void) {
    CHECK(hd_rumble_bt_period_ns() == 10666666ULL, "period %llu", (unsigned long long)hd_rumble_bt_period_ns());
    uint64_t last = 0;
    CHECK(hd_rumble_bt_keep_sending(0, 1000, &last) == 0, "no signal and no history keeps idle");
    CHECK(last == 0, "idle last_signal");
    CHECK(hd_rumble_bt_keep_sending(1, 1000, &last) == 1 && last == 1000, "signal starts flush window");
    CHECK(hd_rumble_bt_keep_sending(0, 1000 + 1999999999ULL, &last) == 1, "still sending before 2 s");
    CHECK(hd_rumble_bt_keep_sending(0, 1000 + 2000000000ULL, &last) == 0, "idle after 2 s");
    CHECK(hd_rumble_bt_keep_sending(0, 1000 + 5000000000ULL, &last) == 0, "stays idle");
    CHECK(hd_rumble_bt_keep_sending(1, 9000000000ULL, &last) == 1 && last == 9000000000ULL, "signal wakes flush window");
}

static void test_synth_4ch_and_intensity(void) {
    HdRumbleValue l = {0.25f, 160.0f, 0.1f, 320.0f};
    HdRumbleValue r = {0.3f, 180.0f, 0.05f, 420.0f};
    static float a[512 * 4], b[512 * 4], z[512 * 4], c[512 * 4], d[512 * 4];
    HdRumbleSynth sa, sb, sz, sc, sd;
    hd_rumble_synth_init(&sa, 0);
    hd_rumble_synth_init(&sb, 0);
    hd_rumble_synth_init(&sz, 0);
    hd_rumble_synth_init(&sc, 0);
    hd_rumble_synth_init(&sd, 0);
    hd_rumble_synth_set_target(&sa, &l, &r, 1.0f);
    hd_rumble_synth_set_target(&sb, &l, &r, 0.5f);
    hd_rumble_synth_set_target(&sz, &l, &r, 0.0f);
    hd_rumble_synth_set_target(&sc, &l, &r, 5.0f);
    hd_rumble_synth_set_target(&sd, &l, &r, NAN);
    hd_rumble_synth_stereo_4ch(&sa, a, 512);
    hd_rumble_synth_stereo_4ch(&sb, b, 512);
    hd_rumble_synth_stereo_4ch(&sz, z, 512);
    hd_rumble_synth_stereo_4ch(&sc, c, 512);
    hd_rumble_synth_stereo_4ch(&sd, d, 512);

    int silent_audio = 1, silent_zero = 1, silent_nan = 1, nonzero = 0, bounded = 1, same_clamp = 1;
    double max_ratio_err = 0.0;
    for (int i = 0; i < 512 * 4; i++) {
        if (i % 4 == 0 || i % 4 == 1) {
            if (a[i] != 0.0f || b[i] != 0.0f || z[i] != 0.0f) silent_audio = 0;
        } else {
            if (a[i] != 0.0f) nonzero = 1;
        }
        if (!isfinite(a[i])) bounded = 0;
        if (fabsf(a[i]) > HD_RUMBLE_OUTPUT_CEILING + 1e-5f) bounded = 0;
        if (z[i] != 0.0f) silent_zero = 0;
        if (d[i] != 0.0f) silent_nan = 0;
        if (a[i] != c[i]) same_clamp = 0;
        double err = fabs((double)a[i] - 2.0 * (double)b[i]);
        if (err > max_ratio_err) max_ratio_err = err;
    }
    CHECK(silent_audio, "channels 0 and 1 must stay 0.0f audio");
    CHECK(nonzero, "channels 2 and 3 must carry haptics");
    CHECK(bounded, "output must stay finite and within the 0.8 ceiling");
    CHECK(max_ratio_err <= 1e-5, "intensity 0.5 scales output by 0.5, max err %.3g", max_ratio_err);
    CHECK(silent_zero, "intensity 0.0 must give exact zero silence");
    CHECK(silent_nan, "NaN intensity must give exact zero silence");
    CHECK(same_clamp, "intensity above 1 clamps to 1");
}

static void test_synth_stop_watchdog_and_limits(void) {
    HdRumbleValue l = {0.5f, 160.0f, 0.2f, 320.0f};
    HdRumbleValue r = {0.5f, 160.0f, 0.2f, 320.0f};
    HdRumbleValue zero = {0.0f, 160.0f, 0.0f, 320.0f};
    static float buf[HD_RUMBLE_SLOT_FRAMES * 4];

    HdRumbleSynth s;
    hd_rumble_synth_init(&s, 0);
    hd_rumble_synth_set_target(&s, &zero, &zero, 1.0f);
    hd_rumble_synth_stereo_4ch(&s, buf, HD_RUMBLE_SLOT_FRAMES);
    int silent = 1;
    for (int i = 0; i < HD_RUMBLE_SLOT_FRAMES * 4; i++) if (buf[i] != 0.0f) silent = 0;
    CHECK(silent, "zero target must synthesize exact silence");

    hd_rumble_synth_set_target(&s, &l, &r, 1.0f);
    hd_rumble_synth_stereo_4ch(&s, buf, HD_RUMBLE_SLOT_FRAMES);
    float peak = 0.0f;
    for (int f = 0; f < HD_RUMBLE_SLOT_FRAMES; f++) {
        float v = fabsf(buf[f * 4 + 2]);
        if (v > peak) peak = v;
    }
    CHECK(peak > 0.01f, "nonzero target produces output, peak %.4f", peak);

    hd_rumble_synth_reset(&s);
    hd_rumble_synth_stereo_4ch(&s, buf, HD_RUMBLE_SLOT_FRAMES);
    silent = 1;
    for (int i = 0; i < HD_RUMBLE_SLOT_FRAMES * 4; i++) if (buf[i] != 0.0f) silent = 0;
    CHECK(silent, "reset must give exact zero stop silence");

    hd_rumble_synth_init(&s, 0);
    hd_rumble_synth_set_target(&s, &l, &r, 1.0f);
    for (int blk = 0; blk < 4; blk++) hd_rumble_synth_stereo_4ch(&s, buf, HD_RUMBLE_SLOT_FRAMES);
    hd_rumble_synth_set_target(&s, &zero, &zero, 1.0f);
    for (int blk = 0; blk < 48; blk++) hd_rumble_synth_stereo_4ch(&s, buf, HD_RUMBLE_SLOT_FRAMES);
    peak = 0.0f;
    for (int i = 0; i < HD_RUMBLE_SLOT_FRAMES * 4; i++) {
        float v = fabsf(buf[i]);
        if (v > peak) peak = v;
    }
    CHECK(peak < 1e-5f, "zero target decays to silence, peak %.3g", peak);

    // Silence watchdog: 1 s without a new target silences the voices; refreshing every 5 ms stays on.
    int blocks = 1500 * 48 / HD_RUMBLE_SLOT_FRAMES;
    int b900 = 900 * 48 / HD_RUMBLE_SLOT_FRAMES;
    int b1400 = 1400 * 48 / HD_RUMBLE_SLOT_FRAMES;
    hd_rumble_synth_init(&s, 0);
    hd_rumble_synth_set_target(&s, &l, &r, 1.0f);
    float p900 = 0.0f, p1400 = 0.0f;
    for (int blk = 0; blk < blocks; blk++) {
        hd_rumble_synth_stereo_4ch(&s, buf, HD_RUMBLE_SLOT_FRAMES);
        float bp = 0.0f;
        for (int f = 0; f < HD_RUMBLE_SLOT_FRAMES; f++) {
            float v = fabsf(buf[f * 4 + 2]);
            if (v > bp) bp = v;
        }
        if (blk == b900) p900 = bp;
        if (blk == b1400) p1400 = bp;
    }
    CHECK(p900 > 0.01f, "still rumbling at 0.9 s, peak %.4f", p900);
    CHECK(p1400 < 1e-3f, "watchdog silenced after 1 s without targets, peak %.4g", p1400);

    hd_rumble_synth_init(&s, 0);
    float q1400 = 0.0f;
    for (int blk = 0; blk < blocks; blk++) {
        hd_rumble_synth_set_target(&s, &l, &r, 1.0f);
        hd_rumble_synth_stereo_4ch(&s, buf, HD_RUMBLE_SLOT_FRAMES);
        if (blk == b1400) {
            for (int f = 0; f < HD_RUMBLE_SLOT_FRAMES; f++) {
                float v = fabsf(buf[f * 4 + 2]);
                if (v > q1400) q1400 = v;
            }
        }
    }
    CHECK(q1400 > 0.01f, "5 ms target refresh keeps vibration active, peak %.4f", q1400);

    // Saturation: full amplitude on both bands on both sides stays under the output ceiling.
    HdRumbleValue full = {1.0f, 160.0f, 1.0f, 320.0f};
    hd_rumble_synth_init(&s, 0);
    hd_rumble_synth_set_target(&s, &full, &full, 1.0f);
    float maxv = 0.0f;
    for (int blk = 0; blk < 8; blk++) {
        hd_rumble_synth_stereo_4ch(&s, buf, HD_RUMBLE_SLOT_FRAMES);
        for (int i = 0; i < HD_RUMBLE_SLOT_FRAMES * 4; i++) {
            float v = fabsf(buf[i]);
            if (v > maxv) maxv = v;
        }
    }
    CHECK(maxv <= HD_RUMBLE_OUTPUT_CEILING + 1e-5f && maxv > 0.5f, "output ceiling, max %.4f", maxv);

    hd_rumble_synth_stereo_4ch(NULL, buf, 4);
    hd_rumble_synth_stereo_4ch(&s, NULL, 4);
    hd_rumble_synth_stereo_4ch(&s, buf, 0);
    CHECK(1, "null and zero-frame synth calls are safe");
}

static void test_audio_endpoint_match(void) {
    CHECK(hd_rumble_match_audio_endpoint("Wireless Controller", 4, 48000, 0) == 1, "Wireless Controller 4ch 48k");
    CHECK(hd_rumble_match_audio_endpoint("Speakers (DualSense Wireless Controller)", 4, 48000, 0) == 1, "DualSense endpoint");
    CHECK(hd_rumble_match_audio_endpoint("dualsense usb audio", 6, 48000, 0) == 1, "more than 4 channels ok");
    CHECK(hd_rumble_match_audio_endpoint("DualSense", 4, 48000, 1) == 0, "primary/default endpoint is never matched");
    CHECK(hd_rumble_match_audio_endpoint("Xbox Wireless Controller", 4, 48000, 0) == 0, "Xbox name rejected");
    CHECK(hd_rumble_match_audio_endpoint("DualSense", 2, 48000, 0) == 0, "stereo rejected");
    CHECK(hd_rumble_match_audio_endpoint("DualSense", 4, 44100, 0) == 0, "44.1 kHz rejected");
    CHECK(hd_rumble_match_audio_endpoint("Speakers (Realtek(R) Audio)", 4, 48000, 0) == 0, "unrelated endpoint rejected");
    CHECK(hd_rumble_match_audio_endpoint(NULL, 4, 48000, 0) == 0, "null name rejected");
    CHECK(hd_rumble_match_audio_endpoint("", 4, 48000, 0) == 0, "empty name rejected");

    CHECK(hd_rumble_supported_dualsense(0x054C, 0x0CE6) == 1, "DualSense PID 0x0CE6");
    CHECK(hd_rumble_supported_dualsense(0x054C, 0x0DF2) == 1, "DualSense PID 0x0DF2");
    CHECK(hd_rumble_supported_dualsense(0x054C, 0x0CE7) == 0, "unknown Sony PID rejected");
    CHECK(hd_rumble_supported_dualsense(0x045E, 0x0CE6) == 0, "wrong vendor rejected");
}

static void test_safe_fallback(void) {
    HdRumbleValue l = {0.5f, 160.0f, 0.2f, 320.0f};
    HdRumbleValue r = {0.5f, 160.0f, 0.2f, 320.0f};
    hd_rumble_init();
    int logs = hd_rumble_log_count();
    CHECK(hd_rumble_attach(-1, 1, 0x054C, 0x0CE6, 1) == 0, "slot -1 rejected");
    CHECK(hd_rumble_attach(HD_RUMBLE_SLOTS, 1, 0x054C, 0x0CE6, 1) == 0, "slot 4 rejected");
    CHECK(hd_rumble_log_count() == logs, "invalid slots do not log");
    CHECK(hd_rumble_attach(0, 7, 0x045E, 0x02EA, 0) == 0, "non DualSense rejected");
    CHECK(hd_rumble_attach(0, 7, 0x054C, 0x0CE6, 0) == 0, "is_dualsense 0 rejected");
    CHECK(hd_rumble_attach(0, 7, 0x054C, 0x0CE7, 1) == 0, "unsupported PID rejected");
    CHECK(hd_rumble_log_count() == logs, "non supported pads do not log");
    for (int i = 0; i < 200; i++) {
        CHECK(hd_rumble_attach(0, 42, 0x054C, 0x0CE6, 1) == 0, "no transport returns 0");
    }
    CHECK(hd_rumble_log_count() == logs + 1, "repeated attach failure logs once per slot");
    for (int i = 0; i < 200; i++) {
        CHECK(hd_rumble_attach(1, 43, 0x054C, 0x0DF2, 1) == 0, "slot 1 no transport returns 0");
    }
    CHECK(hd_rumble_log_count() == logs + 2, "second slot logs once");
    for (int s = 0; s < HD_RUMBLE_SLOTS; s++) CHECK(hd_rumble_active(s) == 0, "slot %d inactive", s);
    CHECK(hd_rumble_active(-1) == 0 && hd_rumble_active(99) == 0, "out of range active is 0");
    CHECK(hd_rumble_send(0, NULL, &r, 1.0f) == 0, "send null left returns 0");
    CHECK(hd_rumble_send(0, &l, NULL, 1.0f) == 0, "send null right returns 0");
    CHECK(hd_rumble_send(-1, &l, &r, 1.0f) == 0, "send bad slot returns 0");
    clock_t t0 = clock();
    int all_zero = 1;
    for (int i = 0; i < 200000; i++) {
        if (hd_rumble_send(i % HD_RUMBLE_SLOTS, &l, &r, 1.0f) != 0) all_zero = 0;
    }
    clock_t t1 = clock();
    CHECK(all_zero, "send without attachment returns 0");
    CHECK((double)(t1 - t0) / (double)CLOCKS_PER_SEC < 0.5, "fallback send is non blocking");
    CHECK(hd_rumble_log_count() == logs + 2, "send never logs");
    hd_rumble_stop(0);
    hd_rumble_stop(-1);
    hd_rumble_stop(99);
    hd_rumble_stop_all();
    hd_rumble_detach(0);
    hd_rumble_detach(-1);
    hd_rumble_detach(99);
    hd_rumble_shutdown();
    hd_rumble_shutdown();
    hd_rumble_init();
    CHECK(hd_rumble_active(0) == 0, "reinit safe");
    CHECK(hd_rumble_send(0, &l, &r, 1.0f) == 0, "send after shutdown returns 0");
}

typedef struct GoldenRun {
    HdRumbleSynth synth;
    FILE *gold;
    char name[32];
    float intensity;
    double maxdiff;
    size_t frames;
} GoldenRun;

static void golden_fill(GoldenRun *g, int frames) {
    float buf[HD_RUMBLE_SLOT_FRAMES * 4];
    int left = frames;
    while (left > 0) {
        int n = left > HD_RUMBLE_SLOT_FRAMES ? HD_RUMBLE_SLOT_FRAMES : left;
        hd_rumble_synth_stereo_4ch(&g->synth, buf, n);
        for (int f = 0; f < n; f++) {
            float want[2] = {0.0f, 0.0f};
            size_t got = fread(want, sizeof(float), 2, g->gold);
            CHECK(got == 2, "golden %s short read at frame %zu", g->name, g->frames);
            CHECK(buf[f * 4] == 0.0f && buf[f * 4 + 1] == 0.0f, "golden %s ch0/ch1 not zero", g->name);
            double dl = fabs((double)buf[f * 4 + 2] - (double)want[0]);
            double dr = fabs((double)buf[f * 4 + 3] - (double)want[1]);
            if (dl > g->maxdiff) g->maxdiff = dl;
            if (dr > g->maxdiff) g->maxdiff = dr;
            g->frames++;
        }
        left -= n;
    }
}

static void test_golden(const char *dir) {
    char path[1024];
    snprintf(path, sizeof path, "%s/dualsense.txt", dir);
    FILE *f = fopen(path, "r");
    CHECK(f != NULL, "open golden scenario %s", path);
    if (!f) return;
    char line[512];
    GoldenRun g;
    memset(&g, 0, sizeof g);
    int open = 0;
    while (fgets(line, sizeof line, f)) {
        char *hash = strchr(line, '#');
        if (hash) *hash = '\0';
        char cmd[32] = "";
        if (sscanf(line, "%31s", cmd) != 1) continue;
        if (strcmp(cmd, "case") == 0) {
            if (open) {
                float extra = 0.0f;
                CHECK(fread(&extra, sizeof extra, 1, g.gold) == 0, "golden %s extra data", g.name);
                fclose(g.gold);
                printf("ok golden %-6s frames=%zu max_diff=%.3g\n", g.name, g.frames, g.maxdiff);
                CHECK(g.maxdiff <= 1e-5, "golden %s max diff %.3g exceeds 1e-5", g.name, g.maxdiff);
                CHECK(g.frames > 0, "golden %s has frames", g.name);
                open = 0;
            }
            char name[32] = "";
            int volume = 100, crisp = 0;
            CHECK(sscanf(line, "%31s %31s %d %d", cmd, name, &volume, &crisp) == 4, "case line %s", line);
            memset(&g, 0, sizeof g);
            snprintf(g.name, sizeof g.name, "%s", name);
            g.intensity = (float)volume / 100.0f;
            char gpath[1024];
            snprintf(gpath, sizeof gpath, "%s/%s.f32", dir, name);
            g.gold = fopen(gpath, "rb");
            CHECK(g.gold != NULL, "open golden waveform %s", gpath);
            if (!g.gold) continue;
            hd_rumble_synth_init(&g.synth, crisp);
            open = 1;
        } else if (strcmp(cmd, "fill") == 0 && open) {
            int frames = 0;
            CHECK(sscanf(line, "%31s %d", cmd, &frames) == 2, "fill line %s", line);
            golden_fill(&g, frames);
        } else if (strcmp(cmd, "target") == 0 && open) {
            float v[8] = {0};
            int n = sscanf(line, "%31s %f %f %f %f %f %f %f %f", cmd, &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7]);
            CHECK(n == 9, "target line fields %d", n);
            HdRumbleValue l = {v[0], v[1], v[2], v[3]};
            HdRumbleValue r = {v[4], v[5], v[6], v[7]};
            hd_rumble_synth_set_target(&g.synth, &l, &r, g.intensity);
        } else if (strcmp(cmd, "case") != 0 && strcmp(cmd, "fill") != 0 && strcmp(cmd, "target") != 0) {
            CHECK(0, "unknown golden command %s", cmd);
        }
    }
    if (open) {
        float extra = 0.0f;
        CHECK(fread(&extra, sizeof extra, 1, g.gold) == 0, "golden %s extra data", g.name);
        fclose(g.gold);
        printf("ok golden %-6s frames=%zu max_diff=%.3g\n", g.name, g.frames, g.maxdiff);
        CHECK(g.maxdiff <= 1e-5, "golden %s max diff %.3g exceeds 1e-5", g.name, g.maxdiff);
        CHECK(g.frames > 0, "golden %s has frames", g.name);
    }
    fclose(f);
}

static void test_chunk_independence(void) {
    HdRumbleValue l = {0.25f, 160.0f, 0.1f, 320.0f};
    HdRumbleValue r = {0.3f, 180.0f, 0.05f, 420.0f};
    static float ref[2048 * 4], out[2048 * 4];
    HdRumbleSynth s;
    hd_rumble_synth_init(&s, 1);
    hd_rumble_synth_set_target(&s, &l, &r, 1.0f);
    hd_rumble_synth_stereo_4ch(&s, ref, 2048);
    int chunks[4] = {1, 64, 480, 1024};
    int same = 1;
    for (int ci = 0; ci < 4; ci++) {
        hd_rumble_synth_init(&s, 1);
        hd_rumble_synth_set_target(&s, &l, &r, 1.0f);
        int done = 0, chunk = chunks[ci];
        while (done < 2048) {
            int n = 2048 - done;
            if (n > chunk) n = chunk;
            hd_rumble_synth_stereo_4ch(&s, out + done * 4, n);
            done += n;
        }
        if (memcmp(ref, out, sizeof ref) != 0) same = 0;
    }
    CHECK(same, "output must not depend on host chunk size");
}

int main(int argc, char **argv) {
    test_crc_and_bt_reports();
    test_bt_pacing();
    test_synth_4ch_and_intensity();
    test_synth_stop_watchdog_and_limits();
    test_audio_endpoint_match();
    test_safe_fallback();
    test_chunk_independence();
    if (argc > 1) test_golden(argv[1]);
    else CHECK(0, "missing golden directory argument");
    printf("%s: %d checks, %d failures\n", g_failures ? "FAIL" : "ok", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
"""


def find_clang() -> str:
    candidates = []
    if os.name == "nt":
        candidates += [
            Path(r"C:\CraftedToolchain\bin\clang.exe"),
            Path(r"C:\msys64\clang64\bin\clang.exe"),
        ]
    env = os.environ.get("CRAFTED_TOOLCHAIN")
    if env:
        candidates.append(Path(env) / "bin" / ("clang.exe" if os.name == "nt" else "clang"))
    for c in candidates:
        if c.is_file():
            return str(c)
    found = shutil.which("clang")
    if found:
        return found
    raise SystemExit("clang not found (expected C:\\CraftedToolchain\\bin\\clang.exe)")


def main() -> int:
    clang = find_clang()
    exe_suffix = ".exe" if os.name == "nt" else ""
    with tempfile.TemporaryDirectory() as tmp:
        tmpdir = Path(tmp)
        harness = tmpdir / "harness.c"
        harness.write_text(HARNESS, encoding="utf-8")
        exe = tmpdir / ("hd_rumble_harness" + exe_suffix)
        cmd = [
            clang, "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror",
            "-DHD_RUMBLE_TEST_HARNESS", "-I", str(ROOT / "runtime"),
            str(ROOT / "runtime" / "hd_rumble.c"), str(harness),
            "-o", str(exe), "-lm",
        ]
        subprocess.run(cmd, cwd=ROOT, check=True)
        res = subprocess.run([str(exe), str(GOLDEN)], cwd=ROOT, capture_output=True, text=True)
        sys.stdout.write(res.stdout)
        sys.stderr.write(res.stderr)
        if res.returncode != 0:
            print("HD rumble harness failed")
            return 1
        # Normal runtime build of hd_rumble.c with SDL3 and runtime headers, warnings are errors.
        include_dirs = []
        if os.name == "nt":
            tc_inc = Path(r"C:\CraftedToolchain\include")
            if (tc_inc / "SDL3" / "SDL.h").is_file():
                include_dirs = ["-idirafter", str(tc_inc)]
        if include_dirs:
            obj = tmpdir / ("hd_rumble" + ".o")
            compile_cmd = [
                clang, "-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror",
                "-fno-strict-aliasing", "-march=x86-64-v3", "-D_WIN32_WINNT=0x0A00" if os.name == "nt" else "-D_POSIX_C_SOURCE=200809L",
                "-I", str(ROOT / "runtime"), *include_dirs,
                "-c", str(ROOT / "runtime" / "hd_rumble.c"), "-o", str(obj),
            ]
            subprocess.run(compile_cmd, cwd=ROOT, check=True)
            print("ok runtime compile: runtime/hd_rumble.c with -O2 -Wall -Wextra -Werror")
    print("All HD rumble tests passed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
