// HD rumble output for DualSense controllers: RenHDrum (MIT) dual-band voice-coil synthesis for a wired 4-channel
// 48 kHz USB audio stream and Bluetooth HID output report 0x32. Slots are the local player slots from input.h;
// attach returns 1 when the slot has an HD output path and 0 to keep standard SDL rumble.
#pragma once
#include <stddef.h>
#include <stdint.h>

typedef struct HdRumbleValue {
    float amp_low;
    float freq_low;
    float amp_high;
    float freq_high;
} HdRumbleValue;

void hd_rumble_init(void);
void hd_rumble_shutdown(void);
int  hd_rumble_attach(int slot, uint32_t sdl_instance_id, uint16_t vendor_id, uint16_t product_id, int is_dualsense);
void hd_rumble_detach(int slot);
int  hd_rumble_active(int slot);
int  hd_rumble_send(int slot, const HdRumbleValue *left, const HdRumbleValue *right, float intensity_0_1);
void hd_rumble_stop(int slot);
void hd_rumble_stop_all(void);

// ---- internal and test helpers (used by runtime/hd_rumble.c and tests/hd_rumble_test.py's C harness)
#define HD_RUMBLE_SLOTS 4
#define HD_RUMBLE_SAMPLE_RATE 48000
#define HD_RUMBLE_CHANNELS 4
#define HD_RUMBLE_LEFT_CHANNEL 2
#define HD_RUMBLE_RIGHT_CHANNEL 3
#define HD_RUMBLE_SLOT_FRAMES 256
#define HD_RUMBLE_OUTPUT_CEILING 0.8f
#define HD_RUMBLE_SMOOTHING_MS 4.0
#define HD_RUMBLE_WATCHDOG_FRAMES 48000u

#define HD_RUMBLE_BT_FRAMES 32
#define HD_RUMBLE_BT_DECIMATION 16
#define HD_RUMBLE_BT_SOURCE_FRAMES (HD_RUMBLE_BT_FRAMES * HD_RUMBLE_BT_DECIMATION)
#define HD_RUMBLE_BT_PERIOD_NS 10666666ULL
#define HD_RUMBLE_BT_IDLE_NS 2000000000ULL
#define HD_RUMBLE_BT_REPORT_SIZE 142
#define HD_RUMBLE_BT31_REPORT_SIZE 78
#define HD_RUMBLE_BT_BUFFER_LENGTH 0xFF
#define HD_RUMBLE_BT_PCM_OFFSET 13

typedef struct HdRumbleVoice {
    double phase_low;
    double phase_high;
    float amp_low;
    float amp_high;
    float freq_low;
    float freq_high;
} HdRumbleVoice;

typedef struct HdRumbleSynth {
    float gain;
    int crisp_notes;
    float smoothing;
    HdRumbleValue target_l, target_r;
    HdRumbleValue latest_l, latest_r;
    HdRumbleValue raw_l, raw_r;
    HdRumbleValue latest_raw_l, latest_raw_r;
    HdRumbleValue slot_l, slot_r;
    int crisp_l, crisp_r;
    int slot_frames_left;
    uint32_t frames_since_set;
    HdRumbleVoice voice_l, voice_r;
} HdRumbleSynth;

// 4-channel 48 kHz float synthesizer following RenHDrum's DualSenseHapticsDsp: amp band shapes with sqrt, 0.8
// output ceiling from intensity_0_1, 4 ms one-pole smoothing, 256 frame target slots, 1 s silence watchdog.
// crisp_notes enables the optional 2 slot +3 dB accent and 6 slot -3 dB dip envelope.
void hd_rumble_synth_init(HdRumbleSynth *s, int crisp_notes);
void hd_rumble_synth_reset(HdRumbleSynth *s);
void hd_rumble_synth_set_target(HdRumbleSynth *s, const HdRumbleValue *left, const HdRumbleValue *right,
                                float intensity_0_1);
// Fills frames interleaved 4-channel float frames: ch0 and ch1 are 0.0f audio, ch2 is the left motor, ch3 the right.
void hd_rumble_synth_stereo_4ch(HdRumbleSynth *s, float *out_interleaved, int frames);

// CRC-32 (polynomial 0xEDB88320) of the 0xA2 HID header byte followed by data, as Sony Bluetooth reports use.
uint32_t hd_rumble_crc32_bt(const uint8_t *data, size_t len);
// Packs 512 4-channel 48 kHz frames into a 142 byte DualSense Bluetooth report 0x32: 32 stereo 3 kHz s8 frames
// from a 16:1 block average of ch2 and ch3, seq and counter fields, CRC-32 in bytes 138..141. Returns 1 when the
// PCM has signal, 0 when silent, negative on bad arguments.
int hd_rumble_pack_bt_0x32(uint8_t *out, const float *pcm_4ch, int frames, uint8_t seq, uint8_t counter);
// Packs the 78 byte DualSense Bluetooth report 0x31 with a zero state payload and the CRC-32 in bytes 74..77.
int hd_rumble_pack_bt_0x31(uint8_t *out, uint8_t seq);

typedef struct HdRumbleBtPacker {
    uint8_t seq;
    uint8_t counter;
    uint64_t last_signal_ns;
} HdRumbleBtPacker;

void hd_rumble_bt_packer_init(HdRumbleBtPacker *p);
int hd_rumble_bt_packer_next(HdRumbleBtPacker *p, uint8_t *out, const float *pcm_4ch, int frames, uint64_t now_ns);
// 1 while Bluetooth reports must keep going: signal now, or less than 2 s since the last non-silent block.
int hd_rumble_bt_keep_sending(int signal, uint64_t now_ns, uint64_t *last_signal_ns);
uint64_t hd_rumble_bt_period_ns(void);

// 1 for a usable DualSense 4-channel 48 kHz playback endpoint, 0 for anything else (including the primary output).
int hd_rumble_match_audio_endpoint(const char *name, int channels, int freq, int is_primary);
int hd_rumble_supported_dualsense(uint16_t vendor_id, uint16_t product_id);
int hd_rumble_log_count(void);
