/* SPDX-License-Identifier: MPL-2.0 */
/* HARMONIX-32 DSP engine:
 *   - True 32-Harmonic Kawai K5000-style Additive Synthesizer (6 polyphonic voices)
 *   - 12 base 32-harmonic spectra with continuous A <-> B Morph + Morph/Formant LFO
 *   - Odd/Even harmonic balance, Spectral Tilt, Spectral Comb notches, Formant Filter
 *   - Real-time Inharmonic Stretch (4 live frequency-stretched glass/bell partials per voice)
 *   - Dual-table per-voice Harmonic Envelope crossfade + detuned stereo harmonic layer
 *   - 3-Phase Stereo Chorus, Ping-Pong Delay, and Velvet Cathedral Shimmer Reverb
 *
 * Compiled at -O2 (fm1.toml: o2 = ["dsp/hx_dsp.c"]).
 * Hot per-sample inner loop runs from SRAM (PLAT_RAM_CODE) with zero XIP calls.
 * Single-precision float only; no doubles, no libm, no 64-bit divisions. */

#include <stdint.h>
#include "plat.h"
#include "fastmath.h"
#include "hx_dsp.h"

#define HX_SR       44117.6f
#define HX_INV_SR   (1.0f / HX_SR)

#define WT_LEN      256u
#define WT_MASK     (WT_LEN - 1u)
#define CHR_LEN     2048u
#define CHR_MASK    (CHR_LEN - 1u)
#define DLY_LEN     16384u
#define DLY_MASK    (DLY_LEN - 1u)
#define SHIM_LEN    2048u
#define SHIM_MASK   (SHIM_LEN - 1u)

/* Cathedral Shimmer Reverb (~30 KB float) */
#define RV_AP1 149u
#define RV_AP2 113u
#define RV_AP3 353u
#define RV_AP4 263u
#define RV_LA1 617u
#define RV_LD1 1511u
#define RV_LA2 751u
#define RV_LD2 1153u
#define RV_RA1 659u
#define RV_RD1 1427u
#define RV_RA2 809u
#define RV_RD2 1087u

static float   sine256[WT_LEN];
static float   tbl_base[WT_LEN];        /* Warm lower-harmonic body table */
static float   tbl_full[WT_LEN];        /* Full 32-harmonic sculpted spectrum table */
static float   chr_l[CHR_LEN] PLAT_POOL;
static float   chr_r[CHR_LEN] PLAT_POOL;
static int16_t dly_l[DLY_LEN] PLAT_POOL;
static int16_t dly_r[DLY_LEN] PLAT_POOL;
static float   shim_buf[SHIM_LEN] PLAT_POOL;

static float rv_ap1[RV_AP1] PLAT_POOL;
static float rv_ap2[RV_AP2] PLAT_POOL;
static float rv_ap3[RV_AP3] PLAT_POOL;
static float rv_ap4[RV_AP4] PLAT_POOL;
static float rv_la1[RV_LA1] PLAT_POOL;
static float rv_ld1[RV_LD1] PLAT_POOL;
static float rv_la2[RV_LA2] PLAT_POOL;
static float rv_ld2[RV_LD2] PLAT_POOL;
static float rv_ra1[RV_RA1] PLAT_POOL;
static float rv_rd1[RV_RD1] PLAT_POOL;
static float rv_ra2[RV_RA2] PLAT_POOL;
static float rv_rd2[RV_RD2] PLAT_POOL;

enum {
    ENV_IDLE = 0,
    ENV_ATK,
    ENV_DEC,
    ENV_SUS,
    ENV_REL
};

typedef struct {
    int32_t  note;
    uint32_t age;
    uint8_t  active;
    uint8_t  gate;
    uint8_t  held;
    uint8_t  vel;
    uint8_t  prs;
    uint8_t  amp_st;
    uint8_t  hrm_st;
    float    vel_f;
    float    pitch_cur;
    float    pitch_tgt;
    float    ph1;                       /* Layer 1 32-harmonic phase */
    float    ph2;                       /* Layer 2 detuned harmonic phase */
    float    inh_ph[4];                 /* 4 live frequency-stretched inharmonic bell partials */
    float    amp_env;
    float    hrm_env;
    /* Block-rate computed values */
    float    inc1;
    float    inc2;
    float    inh_inc[4];
    float    hrm_mix_base;
    float    hrm_mix_env;
    float    amp_scale;
    float    pan_l, pan_r;
} hx_voice_t;

typedef struct {
    uint32_t chr_wr;
    float    chr_ph_lo, chr_ph_hi;
    float    chr_lp_l, chr_lp_r;
    uint32_t dly_wr;
    float    dly_lp_l, dly_lp_r;
    float    dly_time_sm;
    uint32_t shim_wr;
    float    shim_ph;
    float    shim_lp;
    uint32_t p_ap1, p_ap2, p_ap3, p_ap4;
    uint32_t p_la1, p_ld1, p_la2, p_ld2;
    uint32_t p_ra1, p_rd1, p_ra2, p_rd2;
    float    rv_lp_l, rv_lp_r;
    float    rv_tank_l, rv_tank_r;
    float    rv_lfo;
    float    dc_xl, dc_yl, dc_xr, dc_yr;
} hx_fx_t;

typedef struct {
    uint32_t n;
    uint8_t  chorus;
    float    detune_mix;
    float    stretch_lvl;
    float    amp_atk, amp_dec, amp_sus, amp_rel;
    float    hrm_atk, hrm_dec, hrm_sus;
    float    chr_inc_lo, chr_inc_hi, chr_dep_lo, chr_dep_hi, chr_wet;
    float    dly_tgt, dly_fb, dly_mix;
    float    rev_decay, rev_mix, rev_shim;
    float    master_tgt;
} hx_block_t;

static const float VOICE_PAN[HX_VOICES] = { -0.82f, 0.82f, -0.50f, 0.50f, -0.22f, 0.22f };
static const float UNI3_DET[3]          = { -0.22f, 0.0f, 0.22f };

static hx_preset_t cur_p;
static hx_voice_t  voices[HX_VOICES];
static hx_fx_t     fx;
static uint32_t    voice_clock = 1u;
static float       gain_now = 0.0f;
static float       lfo_ph = 0.0f;
static float       vib_ph = 0.0f;

static float       ctrl_bend = 0.0f;
static float       ctrl_mod = 0.0f;
static float       ctrl_cprs = 0.0f;
static uint8_t     ctrl_sustain = 0u;
static uint8_t     cfg_bend_range = 2u;
static uint8_t     cfg_vel_curve = 1u;
static uint8_t     cfg_prs_dest = 1u;   /* 0=OFF, 1=FORMANT, 2=MORPH, 3=VIB */
static int32_t     mono_last_note = -1;

static volatile uint8_t demo_on = 0u;
static uint32_t demo_samples = 0u;
static uint32_t demo_step = 0u;
static int8_t   demo_held[4] = { -1, -1, -1, -1 };

static hx_meter_t meter;

/* ----------------------------------------------------- inline SRAM helpers --- */

static inline __attribute__((always_inline)) float hx_tanh(float x)
{
    float x2;
    if (x > 3.0f) return 1.0f;
    if (x < -3.0f) return -1.0f;
    x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

static inline __attribute__((always_inline)) float hx_sin01(float ph)
{
    float x = ph - (float)((int32_t)ph);
    float t, y;
    if (x < 0.0f) x += 1.0f;
    t = x * 2.0f - 1.0f;
    y = 4.0f * t * (1.0f - (t < 0.0f ? -t : t));
    return 0.225f * (y * (y < 0.0f ? -y : y) - y) + y;
}

static inline __attribute__((always_inline)) float hx_wt_read(const float *tbl, float ph)
{
    float pos = ph * (float)WT_LEN;
    uint32_t i0 = ((uint32_t)pos) & WT_MASK;
    uint32_t i1 = (i0 + 1u) & WT_MASK;
    float frac = pos - (float)((uint32_t)pos);
    return tbl[i0] + (tbl[i1] - tbl[i0]) * frac;
}

static inline __attribute__((always_inline)) float hx_read_ring(const float *buf, uint32_t mask,
                                                                uint32_t wr, float delay)
{
    int32_t di = (int32_t)delay;
    float frac = delay - (float)di;
    uint32_t i0 = (wr - (uint32_t)di) & mask;
    uint32_t i1 = (i0 - 1u) & mask;
    return buf[i0] + (buf[i1] - buf[i0]) * frac;
}

static inline __attribute__((always_inline)) float hx_rv_ap(float *buf, uint32_t len, uint32_t *pos,
                                                            float x, float g)
{
    uint32_t p = *pos;
    float d = buf[p];
    float v = x - g * d;
    buf[p] = v;
    if (++p >= len) p = 0u;
    *pos = p;
    return d + g * v;
}

/* ----------------------------------------------------- SRAM hot render loop --- */

static PLAT_RAM_CODE __attribute__((noinline)) void hx_dsp_loop(int32_t *lr, const hx_block_t *b)
{
    uint32_t i, v;
    uint32_t n = b->n;
    float gnow = gain_now;
    float gtgt = b->master_tgt;

    for (i = 0; i < n; i++) {
        float mix_l = 0.0f;
        float mix_r = 0.0f;

        /* ========== 1. 6-VOICE 32-HARMONIC ADDITIVE + INHARMONIC STRETCH ========== */
        for (v = 0; v < HX_VOICES; v++) {
            hx_voice_t *vc = &voices[v];
            float amp, hrm, ph1, ph2, w1, w2, hm, s1, s2, inh = 0.0f, out_l, out_r;
            if (!vc->active) continue;

            /* Amplitude ADSR */
            amp = vc->amp_env;
            if (vc->amp_st == ENV_ATK) {
                amp += (1.03f - amp) * b->amp_atk;
                if (amp >= 1.0f) { amp = 1.0f; vc->amp_st = ENV_DEC; }
            } else if (vc->amp_st == ENV_DEC) {
                amp += (b->amp_sus - amp) * b->amp_dec;
                if (amp <= b->amp_sus + 0.002f) { amp = b->amp_sus; vc->amp_st = ENV_SUS; }
            } else if (vc->amp_st == ENV_SUS) {
                amp += (b->amp_sus - amp) * 0.003f;
            } else {
                amp -= amp * b->amp_rel;
                if (amp < 0.00025f) {
                    vc->amp_env = 0.0f; vc->active = 0u; vc->amp_st = ENV_IDLE; continue;
                }
            }
            vc->amp_env = amp;

            /* Harmonic Brilliance ADSR */
            hrm = vc->hrm_env;
            if (vc->hrm_st == ENV_ATK) {
                hrm += (1.03f - hrm) * b->hrm_atk;
                if (hrm >= 1.0f) { hrm = 1.0f; vc->hrm_st = ENV_DEC; }
            } else if (vc->hrm_st == ENV_DEC) {
                hrm += (b->hrm_sus - hrm) * b->hrm_dec;
            } else if (vc->hrm_st == ENV_SUS) {
                hrm += (b->hrm_sus - hrm) * 0.003f;
            } else {
                hrm -= hrm * b->amp_rel;
                if (hrm < 0.0002f) hrm = 0.0f;
            }
            vc->hrm_env = hrm;

            hm = vc->hrm_mix_base + hrm * vc->hrm_mix_env;
            if (hm > 1.0f) hm = 1.0f;
            if (hm < 0.0f) hm = 0.0f;

            /* Layer 1: Primary 32-harmonic dual-table blend */
            ph1 = vc->ph1 + vc->inc1;
            if (ph1 >= 1.0f) ph1 -= 1.0f;
            vc->ph1 = ph1;
            w1 = hx_wt_read(tbl_base, ph1);
            w2 = hx_wt_read(tbl_full, ph1);
            s1 = w1 + (w2 - w1) * hm;

            /* Layer 2: Subtle detuned stereo additive shimmer */
            ph2 = vc->ph2 + vc->inc2;
            if (ph2 >= 1.0f) ph2 -= 1.0f;
            vc->ph2 = ph2;
            if (b->detune_mix > 0.005f) {
                float d1 = hx_wt_read(tbl_base, ph2);
                float d2 = hx_wt_read(tbl_full, ph2);
                s2 = d1 + (d2 - d1) * hm;
            } else {
                s2 = s1;
            }

            /* Real-time Inharmonic Stretch Partials (crystalline glass bells & singing bowls!) */
            if (b->stretch_lvl > 0.005f) {
                float p0 = vc->inh_ph[0] + vc->inh_inc[0]; if (p0 >= 1.0f) p0 -= 1.0f; vc->inh_ph[0] = p0;
                float p1 = vc->inh_ph[1] + vc->inh_inc[1]; if (p1 >= 1.0f) p1 -= 1.0f; vc->inh_ph[1] = p1;
                float p2 = vc->inh_ph[2] + vc->inh_inc[2]; if (p2 >= 1.0f) p2 -= 1.0f; vc->inh_ph[2] = p2;
                float p3 = vc->inh_ph[3] + vc->inh_inc[3]; if (p3 >= 1.0f) p3 -= 1.0f; vc->inh_ph[3] = p3;
                inh = (hx_sin01(p0) * 0.44f + hx_sin01(p1) * 0.30f + hx_sin01(p2) * 0.22f + hx_sin01(p3) * 0.14f)
                    * b->stretch_lvl * (0.28f + 0.72f * hm);
            }

            out_l = (s1 * (1.0f - b->detune_mix * 0.4f) + s2 * b->detune_mix * 0.55f + inh) * amp * vc->amp_scale;
            out_r = (s2 * (1.0f - b->detune_mix * 0.4f) + s1 * b->detune_mix * 0.55f - inh * 0.85f) * amp * vc->amp_scale;

            mix_l += out_l * vc->pan_l;
            mix_r += out_r * vc->pan_r;
        }

        /* ========== 2. 3-PHASE SILK / ENSEMBLE STEREO CHORUS ========== */
        {
            uint32_t wr = fx.chr_wr;
            chr_l[wr] = mix_l;
            chr_r[wr] = mix_r;
            if (b->chorus != 0u) {
                float plo = fx.chr_ph_lo + b->chr_inc_lo;
                float phi = fx.chr_ph_hi + b->chr_inc_hi;
                float d1, d2, d3, t1, t2, t3;
                if (plo >= 1.0f) plo -= 1.0f;
                if (phi >= 1.0f) phi -= 1.0f;
                fx.chr_ph_lo = plo;
                fx.chr_ph_hi = phi;

                d1 = 270.0f + hx_sin01(plo) * b->chr_dep_lo + hx_sin01(phi) * b->chr_dep_hi;
                d2 = 330.0f + hx_sin01(plo + 0.3333f) * b->chr_dep_lo + hx_sin01(phi + 0.3333f) * b->chr_dep_hi;
                d3 = 390.0f + hx_sin01(plo + 0.6667f) * b->chr_dep_lo + hx_sin01(phi + 0.6667f) * b->chr_dep_hi;

                t1 = hx_read_ring(chr_l, CHR_MASK, wr, d1);
                t2 = 0.5f * (hx_read_ring(chr_l, CHR_MASK, wr, d2) + hx_read_ring(chr_r, CHR_MASK, wr, d2));
                t3 = hx_read_ring(chr_r, CHR_MASK, wr, d3);

                fx.chr_lp_l += ((t1 * 0.58f + t2 * 0.46f) - fx.chr_lp_l) * 0.46f;
                fx.chr_lp_r += ((t3 * 0.58f + t2 * 0.46f) - fx.chr_lp_r) * 0.46f;

                mix_l = mix_l * (1.0f - b->chr_wet * 0.42f) + fx.chr_lp_l * b->chr_wet;
                mix_r = mix_r * (1.0f - b->chr_wet * 0.42f) + fx.chr_lp_r * b->chr_wet;
            }
            fx.chr_wr = (wr + 1u) & CHR_MASK;
        }

        /* ========== 3. STEREO PING-PONG DELAY ========== */
        if (b->dly_mix > 0.002f) {
            uint32_t wr = fx.dly_wr;
            uint32_t dt_l, dt_r;
            float tap_l, tap_r;
            fx.dly_time_sm += (b->dly_tgt - fx.dly_time_sm) * 0.0012f;
            dt_l = (uint32_t)fx.dly_time_sm;
            dt_r = (dt_l * 3u) >> 2;
            if (dt_l < 64u) dt_l = 64u;
            if (dt_l > DLY_LEN - 64u) dt_l = DLY_LEN - 64u;
            if (dt_r < 48u) dt_r = 48u;

            tap_l = (float)dly_l[(wr - dt_l) & DLY_MASK] * (1.0f / 20000.0f);
            tap_r = (float)dly_r[(wr - dt_r) & DLY_MASK] * (1.0f / 20000.0f);
            fx.dly_lp_l += (tap_l - fx.dly_lp_l) * 0.36f;
            fx.dly_lp_r += (tap_r - fx.dly_lp_r) * 0.36f;

            dly_l[wr] = (int16_t)(hx_tanh(mix_l * 0.65f + fx.dly_lp_r * b->dly_fb) * 20000.0f);
            dly_r[wr] = (int16_t)(hx_tanh(mix_r * 0.65f + fx.dly_lp_l * b->dly_fb) * 20000.0f);
            fx.dly_wr = (wr + 1u) & DLY_MASK;

            mix_l += fx.dly_lp_l * b->dly_mix;
            mix_r += fx.dly_lp_r * b->dly_mix;
        }

        /* ========== 4. CATHEDRAL SHIMMER REVERB ========== */
        if (b->rev_mix > 0.002f) {
            float mono = (mix_l + mix_r) * 0.34f;
            float shim = 0.0f;
            float diff, mod_s, tl, tr, rl, rr;

            {
                uint32_t swr = fx.shim_wr;
                shim_buf[swr] = mono + (fx.rv_tank_l + fx.rv_tank_r) * 0.22f;
                if (b->rev_shim > 0.005f) {
                    float sp = fx.shim_ph - (1.0f / (float)SHIM_LEN);
                    float sp2, d1, d2, w1, w2, raw;
                    if (sp < 0.0f) sp += 1.0f;
                    fx.shim_ph = sp;
                    sp2 = sp + 0.5f;
                    if (sp2 >= 1.0f) sp2 -= 1.0f;
                    d1 = 16.0f + sp  * (float)(SHIM_LEN - 64u);
                    d2 = 16.0f + sp2 * (float)(SHIM_LEN - 64u);
                    w1 = 1.0f - (sp  < 0.5f ? (1.0f - 2.0f * sp)  : (2.0f * sp  - 1.0f));
                    w2 = 1.0f - (sp2 < 0.5f ? (1.0f - 2.0f * sp2) : (2.0f * sp2 - 1.0f));
                    raw = hx_read_ring(shim_buf, SHIM_MASK, swr, d1) * w1
                        + hx_read_ring(shim_buf, SHIM_MASK, swr, d2) * w2;
                    fx.shim_lp += (raw - fx.shim_lp) * 0.26f;
                    shim = fx.shim_lp * b->rev_shim;
                }
                fx.shim_wr = (swr + 1u) & SHIM_MASK;
            }

            diff = hx_rv_ap(rv_ap1, RV_AP1, &fx.p_ap1, mono + shim * 0.65f, 0.72f);
            diff = hx_rv_ap(rv_ap2, RV_AP2, &fx.p_ap2, diff, 0.72f);
            diff = hx_rv_ap(rv_ap3, RV_AP3, &fx.p_ap3, diff, 0.62f);
            diff = hx_rv_ap(rv_ap4, RV_AP4, &fx.p_ap4, diff, 0.62f);

            fx.rv_lfo += 0.58f * HX_INV_SR;
            if (fx.rv_lfo >= 1.0f) fx.rv_lfo -= 1.0f;
            mod_s = hx_sin01(fx.rv_lfo) * 9.0f;

            {
                float x = diff + fx.rv_tank_r * b->rev_decay;
                uint32_t p = fx.p_la1;
                uint32_t rp = p + RV_LA1 - (uint32_t)(12 + (int32_t)mod_s);
                if (rp >= RV_LA1) rp -= RV_LA1;
                float d = rv_la1[rp];
                float v1 = x + 0.64f * d;
                float y1 = d - 0.64f * v1;
                rv_la1[p] = v1;
                if (++p >= RV_LA1) p = 0u;
                fx.p_la1 = p;

                p = fx.p_ld1; d = rv_ld1[p]; rv_ld1[p] = y1;
                if (++p >= RV_LD1) p = 0u;
                fx.p_ld1 = p;

                fx.rv_lp_l += (d - fx.rv_lp_l) * 0.44f;
                y1 = hx_rv_ap(rv_la2, RV_LA2, &fx.p_la2, fx.rv_lp_l * b->rev_decay, 0.50f);

                p = fx.p_ld2; tl = rv_ld2[p]; rv_ld2[p] = y1;
                if (++p >= RV_LD2) p = 0u;
                fx.p_ld2 = p;
                fx.rv_tank_l = tl;
            }
            {
                float x = diff + fx.rv_tank_l * b->rev_decay;
                uint32_t p = fx.p_ra1;
                uint32_t rp = p + RV_RA1 - (uint32_t)(12 - (int32_t)mod_s);
                if (rp >= RV_RA1) rp -= RV_RA1;
                float d = rv_ra1[rp];
                float v1 = x + 0.64f * d;
                float y1 = d - 0.64f * v1;
                rv_ra1[p] = v1;
                if (++p >= RV_RA1) p = 0u;
                fx.p_ra1 = p;

                p = fx.p_rd1; d = rv_rd1[p]; rv_rd1[p] = y1;
                if (++p >= RV_RD1) p = 0u;
                fx.p_rd1 = p;

                fx.rv_lp_r += (d - fx.rv_lp_r) * 0.44f;
                y1 = hx_rv_ap(rv_ra2, RV_RA2, &fx.p_ra2, fx.rv_lp_r * b->rev_decay, 0.50f);

                p = fx.p_rd2; tr = rv_rd2[p]; rv_rd2[p] = y1;
                if (++p >= RV_RD2) p = 0u;
                fx.p_rd2 = p;
                fx.rv_tank_r = tr;
            }

            rl = fx.rv_lp_l * 0.56f + tr * 0.44f - fx.rv_lp_r * 0.22f;
            rr = fx.rv_lp_r * 0.56f + tl * 0.44f - fx.rv_lp_l * 0.22f;
            mix_l = mix_l * (1.0f - b->rev_mix * 0.34f) + rl * b->rev_mix * 1.15f;
            mix_r = mix_r * (1.0f - b->rev_mix * 0.34f) + rr * b->rev_mix * 1.15f;
        }

        /* Master stereo DC blocker */
        {
            float yl = mix_l - fx.dc_xl + 0.9985f * fx.dc_yl;
            float yr = mix_r - fx.dc_xr + 0.9985f * fx.dc_yr;
            fx.dc_xl = mix_l; fx.dc_yl = yl;
            fx.dc_xr = mix_r; fx.dc_yr = yr;
            mix_l = yl; mix_r = yr;
        }

        gnow += (gtgt - gnow) * 0.004f;
        mix_l = hx_tanh(mix_l * 0.85f) * gnow;
        mix_r = hx_tanh(mix_r * 0.85f) * gnow;

        lr[2u * i]      = (int32_t)mix_l;
        lr[2u * i + 1u] = (int32_t)mix_r;
    }

    gain_now = gnow;
}

/* ----------------------------------------------------- 32-harmonic generator --- */

/* Generate one of 12 iconic 32-harmonic base spectral profiles */
static float hx_spec_val(uint8_t sp, uint32_t k) /* k = 1..32 */
{
    float fk = (float)k;
    switch (sp) {
    case HX_SP_ORGAN:
        /* Hammond / Pipe organ drawbar harmonics (1,2,3,4,6,8,10,12,16) */
        if (k == 1u) return 1.0f;
        if (k == 2u) return 0.78f;
        if (k == 3u) return 0.64f;
        if (k == 4u) return 0.56f;
        if (k == 6u) return 0.38f;
        if (k == 8u) return 0.42f;
        if (k == 10u) return 0.22f;
        if (k == 12u) return 0.24f;
        if (k == 16u) return 0.20f;
        return 0.02f / fk;

    case HX_SP_SAW:
        return 1.0f / fk;

    case HX_SP_SQR:
        return (k & 1u) ? (1.0f / fk) : 0.0f;

    case HX_SP_BELL:
        if (k == 1u) return 1.0f;
        if (k == 3u || k == 5u || k == 7u || k == 11u || k == 14u || k == 19u || k == 23u)
            return 0.82f / fm_sqrtf(fk);
        return 0.08f / fk;

    case HX_SP_CHOIR: {
        /* 3-formant lush vocal choir envelope across 32 partials */
        float d1 = (fk - 2.2f) * 0.75f;
        float d2 = (fk - 7.5f) * 0.42f;
        float d3 = (fk - 17.0f) * 0.28f;
        return (0.95f / (1.0f + d1 * d1) + 0.65f / (1.0f + d2 * d2) + 0.35f / (1.0f + d3 * d3));
    }

    case HX_SP_BRASS: {
        float d = (fk - 4.0f) * 0.32f;
        return (0.85f / (1.0f + d * d) + 0.30f / fk);
    }

    case HX_SP_CELLO:
        return (k == 1u ? 0.92f : (k == 2u ? 1.0f : (k == 3u ? 0.72f : (0.90f / (fk * 0.85f)))));

    case HX_SP_GLASS:
        /* Shimmering high crystalline K5000 glass! */
        if (k == 1u) return 0.85f;
        if (k == 2u) return 0.35f;
        if (k == 4u || k == 6u || k == 9u || k == 12u || k == 16u || k == 20u || k == 24u || k == 28u)
            return 0.68f / fm_sqrtf(fk * 0.5f);
        return 0.04f;

    case HX_SP_PIPE:
        if (k == 1u) return 1.0f;
        if (k == 2u) return 0.48f;
        if (k == 3u) return 0.34f;
        if (k == 5u) return 0.14f;
        return 0.03f / fk;

    case HX_SP_MARIMBA:
        if (k == 1u) return 1.0f;
        if (k == 4u) return 0.52f;
        if (k == 10u) return 0.24f;
        return 0.02f / fk;

    case HX_SP_PRIME:
        if (k == 1u || k == 2u || k == 3u || k == 5u || k == 7u || k == 11u || k == 13u || k == 17u || k == 19u || k == 23u || k == 29u || k == 31u)
            return 0.92f / fm_sqrtf(fk);
        return 0.0f;

    default: /* HX_SP_FRACTAL: octaves & fifths crystal stack */
        if (k == 1u || k == 2u || k == 3u || k == 4u || k == 6u || k == 8u || k == 12u || k == 16u || k == 24u || k == 32u)
            return 0.95f / fm_sqrtf(fk * 0.7f);
        return 0.05f / fk;
    }
}

/* Recompute all 32 live harmonic bars & synthesize base/full wavetables every block */
static void hx_build_tables(float morph_now, float fmt_pos, float live_hrm_vis)
{
    float h_full[HX_NHARM], h_base[HX_NHARM];
    float tilt_exp = ((float)cur_p.tilt - 50.0f) * 0.032f; /* -1.6 .. +1.6 spectral slope */
    float oe = (float)cur_p.odd_even * 0.02f;              /* -1..+1 odd/even balance */
    float comb_amt = (float)cur_p.comb * 0.01f;
    float fmt_mix = (float)cur_p.fmt_mix * 0.01f;
    float fmt_w = 0.08f + (1.0f - (float)cur_p.fmt_res * 0.0085f) * 0.35f;
    float sum_f = 0.0f, sum_b = 0.0f;
    uint32_t k, i;

    for (k = 0; k < HX_NHARM; k++) {
        uint32_t hn = k + 1u;
        float a = hx_spec_val(cur_p.spec_a, hn);
        float b = hx_spec_val(cur_p.spec_b, hn);
        float v = a + (b - a) * morph_now;
        float norm_k = (float)k * (1.0f / 31.0f);

        /* Odd / Even harmonic balance */
        if (hn > 1u) {
            if (hn & 1u) v *= (oe > 0.0f ? (1.0f - oe * 0.85f) : 1.0f);
            else         v *= (oe < 0.0f ? (1.0f + oe * 0.95f) : (1.0f + oe * 0.45f));
        }

        /* Spectral Tilt (brightness slope across H1..H32) */
        v *= fm_exp2f(tilt_exp * norm_k * 3.0f);

        /* Spectral Comb (carves moving harmonic ripples!) */
        if (comb_amt > 0.01f) {
            float c = 0.5f + 0.5f * fm_sin_turns(norm_k * (2.5f + comb_amt * 5.0f) + lfo_ph);
            v *= (1.0f - comb_amt * 0.88f) + comb_amt * 0.88f * c;
        }

        /* Spectral Formant Filter (Kawai K5000 vocal/resonant window directly on 32 bars!) */
        if (fmt_mix > 0.01f) {
            float d = (norm_k - fmt_pos) / fmt_w;
            float fwin = 1.0f / (1.0f + d * d);
            float d2 = (norm_k - fm_clampf(fmt_pos + 0.36f, 0.0f, 1.0f)) / (fmt_w * 1.3f);
            float fwin2 = 0.55f / (1.0f + d2 * d2);
            float fw = fm_minf(1.25f, fwin + fwin2);
            v *= (1.0f - fmt_mix * 0.88f) + fmt_mix * fw * 1.45f;
        }

        /* Warm body table keeps fundamental + smooth low partials */
        {
            float vb = v * fm_expf(-norm_k * 5.5f);
            h_full[k] = v;
            h_base[k] = vb;
            sum_f += v;
            sum_b += vb;
        }
    }

    {
        float inv_f = 1.0f / fm_maxf(sum_f, 0.65f);
        float inv_b = 1.0f / fm_maxf(sum_b, 0.45f);
        float max_bar = 0.001f;

        for (i = 0; i < WT_LEN; i++) {
            tbl_full[i] = 0.0f;
            tbl_base[i] = 0.0f;
        }

        for (k = 0; k < HX_NHARM; k++) {
            float af = h_full[k] * inv_f * 1.45f;
            float ab = h_base[k] * inv_b * 1.10f;
            uint32_t step = k + 1u;
            if (af > 0.003f) {
                for (i = 0; i < WT_LEN; i++)
                    tbl_full[i] += af * sine256[(i * step) & WT_MASK];
            }
            if (ab > 0.003f) {
                for (i = 0; i < WT_LEN; i++)
                    tbl_base[i] += ab * sine256[(i * step) & WT_MASK];
            }
            {
                float vis = h_base[k] + (h_full[k] - h_base[k]) * live_hrm_vis;
                if (vis > max_bar) max_bar = vis;
            }
        }

        /* Update live 32-bar animated harmonic spectrum meter */
        for (k = 0; k < HX_NHARM; k++) {
            float vis = h_base[k] + (h_full[k] - h_base[k]) * live_hrm_vis;
            int32_t bar = (int32_t)(fm_sqrtf(vis / max_bar) * 255.0f);
            meter.harm_bar[k] = (uint8_t)(bar > 255 ? 255 : (bar < 0 ? 0 : bar));
        }
    }
}

/* ----------------------------------------------------- control-rate helpers --- */

static float hx_env_c(uint8_t val)
{
    float sec = (val == 0u) ? 0.0020f : (0.0026f * fm_exp2f((float)val * 0.114f));
    return 1.0f - fm_expf(-1.0f / (sec * HX_SR));
}

static float hx_curve_vel(uint8_t vel)
{
    float v = (float)vel * (1.0f / 127.0f);
    if (cfg_vel_curve == 0u) return fm_sqrtf(v);
    if (cfg_vel_curve == 2u) return v * v;
    return v;
}

static uint32_t hx_find_voice(int32_t note)
{
    uint32_t i, best = 0u, oldest = 0xFFFFFFFFu;
    for (i = 0; i < HX_VOICES; i++)
        if (voices[i].active && voices[i].note == note) return i;
    for (i = 0; i < HX_VOICES; i++)
        if (!voices[i].active) return i;
    for (i = 0; i < HX_VOICES; i++) {
        if (!voices[i].gate && voices[i].age < oldest) { oldest = voices[i].age; best = i; }
    }
    if (oldest != 0xFFFFFFFFu) return best;
    for (i = 0; i < HX_VOICES; i++) {
        if (voices[i].age < oldest) { oldest = voices[i].age; best = i; }
    }
    return best;
}

static void hx_trigger_voice(uint32_t idx, int32_t note, uint8_t vel, int legato)
{
    hx_voice_t *vc = &voices[idx];
    vc->note = note;
    vc->age = voice_clock++;
    vc->gate = 1u;
    vc->held = 1u;
    vc->vel = vel ? vel : 1u;
    vc->vel_f = hx_curve_vel(vc->vel);
    vc->prs = 0u;
    vc->pitch_tgt = (float)note;
    if (!vc->active || !legato) {
        vc->pitch_cur = (float)note;
        vc->amp_st = ENV_ATK;
        vc->hrm_st = ENV_ATK;
        if (!vc->active) {
            vc->amp_env = 0.0f;
            vc->hrm_env = 0.0f;
            vc->ph1 = 0.0f;
            vc->ph2 = (float)idx * 0.19f;
            vc->inh_ph[0] = vc->inh_ph[1] = vc->inh_ph[2] = vc->inh_ph[3] = 0.0f;
        }
    }
    vc->active = 1u;
}

static void hx_demo_release(void)
{
    uint32_t i;
    for (i = 0; i < 4u; i++) {
        if (demo_held[i] >= 0) {
            hx_dsp_note_off(demo_held[i]);
            demo_held[i] = -1;
        }
    }
}

/* Shimmering Kawai K5000 glass/spectral chord progression */
static void hx_demo_step(uint32_t n)
{
    static const int8_t CHORDS[4][4] = {
        { 50, 57, 64, 69 },     /* Dsus2 */
        { 48, 55, 62, 67 },     /* Csus2 */
        { 45, 52, 60, 64 },     /* Am7 */
        { 43, 50, 59, 66 },     /* Gmaj7 */
    };
    const uint32_t step_len = (uint32_t)(HX_SR * 1.35f);
    const uint32_t gate_len = (uint32_t)(HX_SR * 1.15f);
    uint32_t i;
    if (!demo_on) return;

    if (demo_samples == 0u) {
        uint32_t s = demo_step & 3u;
        for (i = 0; i < 4u; i++) {
            demo_held[i] = CHORDS[s][i];
            hx_dsp_note_on(demo_held[i], 100u);
        }
    }
    demo_samples += n;
    if (demo_samples >= gate_len && demo_held[0] >= 0)
        hx_demo_release();
    if (demo_samples >= step_len) {
        demo_samples = 0u;
        demo_step++;
    }
}

/* --------------------------------------------------------------- public API --- */

void hx_dsp_init(void)
{
    uint32_t i;
    for (i = 0; i < WT_LEN; i++) {
        sine256[i] = fm_sin_turns((float)i * (1.0f / (float)WT_LEN));
        tbl_base[i] = sine256[i];
        tbl_full[i] = sine256[i];
    }
    for (i = 0; i < HX_VOICES; i++) {
        voices[i] = (hx_voice_t){0};
        voices[i].note = -1;
    }
    fx = (hx_fx_t){0};
    fx.dly_time_sm = 7400.0f;
    for (i = 0; i < CHR_LEN; i++)  { chr_l[i] = 0.0f; chr_r[i] = 0.0f; }
    for (i = 0; i < DLY_LEN; i++)  { dly_l[i] = 0; dly_r[i] = 0; }
    for (i = 0; i < SHIM_LEN; i++) shim_buf[i] = 0.0f;
    for (i = 0; i < RV_AP1; i++) rv_ap1[i] = 0.0f;
    for (i = 0; i < RV_AP2; i++) rv_ap2[i] = 0.0f;
    for (i = 0; i < RV_AP3; i++) rv_ap3[i] = 0.0f;
    for (i = 0; i < RV_AP4; i++) rv_ap4[i] = 0.0f;
    for (i = 0; i < RV_LA1; i++) rv_la1[i] = 0.0f;
    for (i = 0; i < RV_LD1; i++) rv_ld1[i] = 0.0f;
    for (i = 0; i < RV_LA2; i++) rv_la2[i] = 0.0f;
    for (i = 0; i < RV_LD2; i++) rv_ld2[i] = 0.0f;
    for (i = 0; i < RV_RA1; i++) rv_ra1[i] = 0.0f;
    for (i = 0; i < RV_RD1; i++) rv_rd1[i] = 0.0f;
    for (i = 0; i < RV_RA2; i++) rv_ra2[i] = 0.0f;
    for (i = 0; i < RV_RD2; i++) rv_rd2[i] = 0.0f;
    meter = (hx_meter_t){0};
    gain_now = 0.0f;
}

void hx_dsp_set_preset(const hx_preset_t *p) { cur_p = *p; }

void hx_dsp_set_global(uint8_t bend_range, uint8_t vel_curve, uint8_t prs_dest)
{
    cfg_bend_range = bend_range ? bend_range : 2u;
    cfg_vel_curve = vel_curve;
    cfg_prs_dest = prs_dest;
}

void hx_dsp_note_on(int32_t note, uint8_t vel)
{
    uint32_t i;
    if (vel == 0u) { hx_dsp_note_off(note); return; }
    if (cur_p.voice_mode == 2u) {
        int legato = (voices[0].active && voices[0].gate && cur_p.glide > 0u);
        mono_last_note = note;
        hx_trigger_voice(0u, note, vel, legato);
    } else if (cur_p.voice_mode == 1u) {
        for (i = 0; i < 3u; i++) hx_trigger_voice(i, note, vel, 0);
    } else {
        hx_trigger_voice(hx_find_voice(note), note, vel, 0);
    }
}

void hx_dsp_note_off(int32_t note)
{
    uint32_t i;
    if (cur_p.voice_mode == 2u) {
        if (note == mono_last_note) {
            voices[0].held = 0u;
            if (!ctrl_sustain) {
                voices[0].gate = 0u;
                if (voices[0].active) { voices[0].amp_st = ENV_REL; voices[0].hrm_st = ENV_REL; }
            }
        }
        return;
    }
    for (i = 0; i < HX_VOICES; i++) {
        if (voices[i].active && voices[i].note == note) {
            voices[i].held = 0u;
            if (!ctrl_sustain) {
                voices[i].gate = 0u;
                voices[i].amp_st = ENV_REL;
                voices[i].hrm_st = ENV_REL;
            }
        }
    }
}

void hx_dsp_poly_pressure(int32_t note, uint8_t prs)
{
    uint32_t i;
    for (i = 0; i < HX_VOICES; i++)
        if (voices[i].active && voices[i].note == note) voices[i].prs = prs;
}

void hx_dsp_channel_pressure(uint8_t prs) { ctrl_cprs = (float)prs * (1.0f / 127.0f); }
void hx_dsp_pitch_bend(int32_t bend14)    { ctrl_bend = fm_clampf((float)bend14 * (1.0f / 8192.0f), -1.0f, 1.0f); }
void hx_dsp_mod_wheel(uint8_t val)        { ctrl_mod = (float)val * (1.0f / 127.0f); }

void hx_dsp_sustain(uint8_t down)
{
    uint32_t i;
    ctrl_sustain = down ? 1u : 0u;
    if (!ctrl_sustain) {
        for (i = 0; i < HX_VOICES; i++) {
            if (voices[i].active && !voices[i].held) {
                voices[i].gate = 0u;
                voices[i].amp_st = ENV_REL;
                voices[i].hrm_st = ENV_REL;
            }
        }
    }
}

void hx_dsp_all_notes_off(void)
{
    uint32_t i;
    ctrl_sustain = 0u;
    mono_last_note = -1;
    for (i = 0; i < HX_VOICES; i++) {
        voices[i].gate = 0u; voices[i].held = 0u;
        if (voices[i].active) { voices[i].amp_st = ENV_REL; voices[i].hrm_st = ENV_REL; }
    }
}

void hx_dsp_panic(void)
{
    uint32_t i;
    demo_on = 0u;
    ctrl_sustain = 0u;
    mono_last_note = -1;
    for (i = 0; i < HX_VOICES; i++) {
        voices[i].active = 0u; voices[i].gate = 0u; voices[i].held = 0u;
        voices[i].amp_env = 0.0f; voices[i].hrm_env = 0.0f;
        voices[i].amp_st = ENV_IDLE; voices[i].hrm_st = ENV_IDLE;
    }
    gain_now = 0.0f;
}

void hx_dsp_demo_toggle(int on)
{
    if (on && !demo_on) { demo_on = 1u; demo_samples = 0u; demo_step = 0u; }
    else if (!on && demo_on) { demo_on = 0u; hx_demo_release(); }
}

int  hx_dsp_demo_running(void)     { return (int)demo_on; }
void hx_dsp_get_meter(hx_meter_t *m) { *m = meter; }

void hx_dsp_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    hx_block_t blk;
    float dt_blk = (float)n * HX_INV_SR;
    float lfo_hz = 0.08f * fm_exp2f((float)cur_p.lfo_rate * 0.060f);
    float vib_hz = 0.45f * fm_exp2f((float)cur_p.vib_rate * 0.052f);
    float lfo_val, vib_val;
    float bend_semi = ctrl_bend * (float)cfg_bend_range;
    float spread_amt = (float)cur_p.spread * 0.01f;
    float det_semi = (float)cur_p.detune * 0.0038f;
    float str_amt = (float)cur_p.stretch * 0.01f;
    float glide_c = (cur_p.voice_mode == 0u || cur_p.glide == 0u)
                  ? 1.0f : (1.0f - fm_expf(-dt_blk / (0.008f + (float)cur_p.glide * 0.005f)));
    float morph_now, fmt_pos, live_hrm = 0.72f, max_amp = 0.0f;
    uint32_t v, active_cnt = 0u;

    if (demo_on)
        hx_demo_step(n);

    lfo_ph += lfo_hz * dt_blk;
    if (lfo_ph >= 1.0f) lfo_ph -= fm_floorf(lfo_ph);
    lfo_val = fm_sin_turns(lfo_ph);

    vib_ph += vib_hz * dt_blk;
    if (vib_ph >= 1.0f) vib_ph -= fm_floorf(vib_ph);
    vib_val = fm_sin_turns(vib_ph);

    /* Modulate Spectral Morph & Formant Filter via LFO + Aftertouch */
    {
        float fl = (float)cur_p.fmt_lfo * 0.0042f;
        float prs_m = (cfg_prs_dest == 2u) ? (ctrl_cprs * 0.55f) : 0.0f;
        float prs_f = (cfg_prs_dest == 1u) ? (ctrl_cprs * 0.45f) : 0.0f;
        morph_now = fm_clampf((float)cur_p.morph * 0.01f + lfo_val * fl * 0.65f + prs_m, 0.0f, 1.0f);
        fmt_pos   = fm_clampf((float)cur_p.fmt_freq * 0.01f + lfo_val * fl + prs_f, 0.02f, 0.96f);
    }

    for (v = 0; v < HX_VOICES; v++) {
        hx_voice_t *vc = &voices[v];
        float prs_f, vib_amt, note_f, f1, f2, pan;
        if (!vc->active) continue;
        active_cnt++;

        vc->pitch_cur += (vc->pitch_tgt - vc->pitch_cur) * glide_c;
        prs_f = fm_maxf((float)vc->prs * (1.0f / 127.0f), ctrl_cprs);
        vib_amt = ((float)cur_p.vib_depth * 0.010f) + ctrl_mod * 0.45f
                + (cfg_prs_dest == 3u ? prs_f * 0.36f : 0.0f);

        note_f = vc->pitch_cur + bend_semi + vib_val * vib_amt;
        if (cur_p.voice_mode == 1u && v < 3u)
            note_f += UNI3_DET[v] * (0.45f + (float)cur_p.detune * 0.015f);

        f1 = 440.0f * fm_exp2f((note_f - 69.0f) * (1.0f / 12.0f));
        f2 = 440.0f * fm_exp2f((note_f + det_semi - 69.0f) * (1.0f / 12.0f));
        vc->inc1 = fm_clampf(f1 * HX_INV_SR, 0.0001f, 0.42f);
        vc->inc2 = fm_clampf(f2 * HX_INV_SR, 0.0001f, 0.42f);

        /* 4 real-time stretched inharmonic ratios (piano/bell stiffness physics!) */
        vc->inh_inc[0] = fm_clampf(vc->inc1 * (2.00f + str_amt * 0.76f), 0.0001f, 0.44f);
        vc->inh_inc[1] = fm_clampf(vc->inc1 * (3.00f + str_amt * 1.48f), 0.0001f, 0.44f);
        vc->inh_inc[2] = fm_clampf(vc->inc1 * (4.00f + str_amt * 2.34f), 0.0001f, 0.44f);
        vc->inh_inc[3] = fm_clampf(vc->inc1 * (5.00f + str_amt * 3.62f), 0.0001f, 0.44f);

        {
            float v_hrm = (1.0f - (float)cur_p.hrm_vel * 0.0080f) + ((float)cur_p.hrm_vel * 0.0080f) * vc->vel_f;
            float env_d = (float)cur_p.hrm_env * 0.01f;
            vc->hrm_mix_base = (1.0f - env_d * 0.85f) * v_hrm;
            vc->hrm_mix_env  = env_d * v_hrm;
            if (vc->amp_env > max_amp) {
                max_amp = vc->amp_env;
                live_hrm = fm_clampf(vc->hrm_mix_base + vc->hrm_env * vc->hrm_mix_env, 0.10f, 1.0f);
            }
        }

        vc->amp_scale = (0.38f + 0.62f * vc->vel_f) * 0.48f;
        pan = VOICE_PAN[v] * spread_amt;
        vc->pan_l = 0.7071f * (1.0f - pan * 0.58f);
        vc->pan_r = 0.7071f * (1.0f + pan * 0.58f);
    }

    /* Rebuild 32-harmonic dynamic wavetables & live 32-bar UI spectrum */
    hx_build_tables(morph_now, fmt_pos, live_hrm);
    meter.active_count = (uint8_t)active_cnt;

    blk.n = n;
    blk.chorus = cur_p.chorus;
    blk.detune_mix = (float)cur_p.detune * 0.01f;
    blk.stretch_lvl = str_amt * 0.68f;
    blk.amp_atk = hx_env_c(cur_p.amp_atk);
    blk.amp_dec = hx_env_c(cur_p.amp_dec);
    blk.amp_sus = (float)cur_p.amp_sus * 0.01f;
    blk.amp_rel = hx_env_c(cur_p.amp_rel);
    blk.hrm_atk = hx_env_c(cur_p.hrm_atk);
    blk.hrm_dec = hx_env_c(cur_p.hrm_dec);
    blk.hrm_sus = (float)cur_p.hrm_sus * 0.01f;

    if (cur_p.chorus == 1u) {
        blk.chr_inc_lo = 0.36f * HX_INV_SR; blk.chr_inc_hi = 0.78f * HX_INV_SR;
        blk.chr_dep_lo = 72.0f; blk.chr_dep_hi = 12.0f; blk.chr_wet = 0.54f;
    } else {
        blk.chr_inc_lo = 0.48f * HX_INV_SR; blk.chr_inc_hi = 5.65f * HX_INV_SR;
        blk.chr_dep_lo = 124.0f; blk.chr_dep_hi = 18.0f; blk.chr_wet = 0.76f;
    }

    blk.dly_tgt = 2400.0f + (float)cur_p.dly_time * 134.0f;
    blk.dly_fb  = 0.42f + (float)cur_p.dly_mix * 0.0028f;
    blk.dly_mix = (float)cur_p.dly_mix * 0.0070f;
    blk.rev_decay = 0.42f + (float)cur_p.rev_size * 0.0054f;
    blk.rev_mix = (float)cur_p.rev_mix * 0.0086f;
    blk.rev_shim = (float)cur_p.rev_shim * 0.0072f;
    blk.master_tgt = (float)master_q12 * (1.0f / 4096.0f) * 8150000.0f;

    PLAT_FAR(hx_dsp_loop)(lr, &blk);
}
