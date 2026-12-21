/* SPDX-License-Identifier: MPL-2.0 */
/* HARMONIX-32 DSP interface:
 *   - True 32-Harmonic Additive Synthesizer inspired by the Kawai K5000
 *   - 6 polyphonic voices with real-time dual-spectrum morphing (12 harmonic profiles)
 *   - Odd/Even harmonic balance, Spectral Tilt, Spectral Comb, Formant Filter
 *   - Real-time Inharmonic Stretch (4 live stretched glass/bell partials per voice!)
 *   - Harmonic Envelope (morphs from warm fundamental to full 32-partial brilliance)
 *   - Quad-Phase Stereo Chorus, Ping-Pong Delay, and Cathedral Shimmer Reverb
 *   - 40 Factory Presets (P00..P39) + 64 Saveable User Slots (U00..U63) */
#pragma once
#include <stdint.h>

#define HX_VOICES    6u
#define HX_NHARM     32u        /* 32 individual harmonic partials H1..H32! */
#define HX_NFACTORY  40u
#define HX_NUSER     64u

/* 12 iconic 32-harmonic base spectra */
enum {
    HX_SP_ORGAN = 0,            /* Drawbar Hammond/Pipe organ harmonics */
    HX_SP_SAW,                  /* Full 1/k bright sawtooth spectrum */
    HX_SP_SQR,                  /* Hollow odd-only square/clarinet spectrum */
    HX_SP_BELL,                 /* Metallic shimmering bell overtones */
    HX_SP_CHOIR,                /* Vocal vowel formant choir harmonics */
    HX_SP_BRASS,                /* Warm peaked brass overtones */
    HX_SP_CELLO,                /* Rich woody bowed string spectrum */
    HX_SP_GLASS,                /* Crystalline upper-harmonic glass prism */
    HX_SP_PIPE,                 /* Airy hollow recorder/flute harmonics */
    HX_SP_MARIMBA,              /* Woody tuned 1-4-10 mallet partials */
    HX_SP_PRIME,                /* Alien prime-number harmonic cluster */
    HX_SP_FRACTAL               /* Shimmering octaves & fifths crystal stack */
};

/* Preset categories */
enum {
    HX_CAT_GLASS = 0,           /* Glass, Bells & Mallets */
    HX_CAT_PAD,                 /* Spectral & Formant Pads */
    HX_CAT_KEYS,                /* Additive Organs, EPs & Acoustic */
    HX_CAT_SYNTH                /* Modern Additive Synth, Bass & FX */
};

/* Preset record: 48 bytes exact */
typedef struct {
    char    name[12];           /* 11 ASCII chars + NUL */
    uint8_t cat;                /* HX_CAT_* (0..3) */
    /* Dual 32-Harmonic Spectrum Engine */
    uint8_t spec_a;             /* HX_SP_* (0..11) Spectrum A */
    uint8_t spec_b;             /* HX_SP_* (0..11) Spectrum B */
    uint8_t morph;              /* 0..100 static A <-> B spectral morph */
    int8_t  odd_even;           /* -50 (odd only) .. 0 .. +50 (even boost) */
    uint8_t tilt;               /* 0..100 spectral brightness slope across H1..H32 */
    uint8_t comb;               /* 0..100 harmonic comb / spectral ripple notches */
    uint8_t stretch;            /* 0..100 real-time inharmonic stretch (glass/bells!) */
    uint8_t detune;             /* 0..100 subtle dual-layer stereo harmonic detune */
    /* Spectral Formant Filter (sculpts all 32 bars directly!) */
    uint8_t fmt_freq;           /* 0..100 formant peak center across H1..H32 */
    uint8_t fmt_res;            /* 0..100 formant sharpness / emphasis */
    uint8_t fmt_mix;            /* 0..100 formant filter depth */
    uint8_t fmt_lfo;            /* 0..100 LFO sweep depth on formant / morph */
    /* Harmonic & Amplitude Envelopes */
    uint8_t amp_atk;            /* 0..100 */
    uint8_t amp_dec;            /* 0..100 */
    uint8_t amp_sus;            /* 0..100 */
    uint8_t amp_rel;            /* 0..100 */
    uint8_t hrm_atk;            /* 0..100 harmonic brilliance envelope attack */
    uint8_t hrm_dec;            /* 0..100 harmonic envelope decay */
    uint8_t hrm_sus;            /* 0..100 harmonic sustain level */
    uint8_t hrm_env;            /* 0..100 harmonic envelope depth */
    uint8_t hrm_vel;            /* 0..100 velocity -> upper harmonic sparkle */
    /* LFO & Voice */
    uint8_t lfo_rate;           /* 0..100 morph/formant LFO speed */
    uint8_t vib_rate;           /* 0..100 */
    uint8_t vib_depth;          /* 0..100 */
    uint8_t voice_mode;         /* 0=POLY6, 1=UNI3, 2=MONO */
    uint8_t glide;              /* 0..100 */
    /* Lush Stereo FX */
    uint8_t chorus;             /* 0=OFF, 1=SILK, 2=ENSEM */
    uint8_t dly_mix;            /* 0..100 */
    uint8_t dly_time;           /* 0..100 */
    uint8_t rev_mix;            /* 0..100 */
    uint8_t rev_size;           /* 0..100 */
    uint8_t rev_shim;           /* 0..100 octave shimmer halo */
    uint8_t spread;             /* 0..100 */
    uint8_t rsv[2];
} hx_preset_t;

_Static_assert(sizeof(hx_preset_t) == 48u, "hx_preset_t size check");

/* Live 32-harmonic bar telemetry for animated UI spectrum analyzer */
typedef struct {
    uint8_t active_count;       /* 0..6 sounding voices */
    uint8_t harm_bar[HX_NHARM]; /* 0..255 live animated heights of all 32 harmonics! */
} hx_meter_t;

void hx_dsp_init(void);
void hx_dsp_set_preset(const hx_preset_t *p);
void hx_dsp_set_global(uint8_t bend_range, uint8_t vel_curve, uint8_t prs_dest);
void hx_dsp_note_on(int32_t note, uint8_t vel);
void hx_dsp_note_off(int32_t note);
void hx_dsp_poly_pressure(int32_t note, uint8_t prs);
void hx_dsp_channel_pressure(uint8_t prs);
void hx_dsp_pitch_bend(int32_t bend14);
void hx_dsp_mod_wheel(uint8_t val);
void hx_dsp_sustain(uint8_t down);
void hx_dsp_all_notes_off(void);
void hx_dsp_panic(void);
void hx_dsp_demo_toggle(int on);
int  hx_dsp_demo_running(void);
void hx_dsp_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void hx_dsp_get_meter(hx_meter_t *m);
