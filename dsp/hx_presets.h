/* SPDX-License-Identifier: MPL-2.0 */
/* HARMONIX-32 40 Factory Presets (P00 .. P39):
 *   P00-P09 : Crystal Glass, Bells & Inharmonic Mallets
 *   P10-P19 : Evolving Spectral & Formant Pads
 *   P20-P29 : Additive Organs, Keys & Acoustic Timbres
 *   P30-P39 : Modern Additive Synth, Bass, Sci-Fi & Init */
#pragma once
#include "hx_dsp.h"

#define HXP(nm, cat, sa, sb, mr, oe, tl, cb, st, dt, \
            ff, fr, fm, fl, \
            aa, ad, as, ar, ha, hd, hs, he, hv, \
            lr, vr, vd, vm, gl, \
            ch, dm, dtm, rm, rs, rsh, sp) \
    { nm, cat, sa, sb, mr, oe, tl, cb, st, dt, \
      ff, fr, fm, fl, \
      aa, ad, as, ar, ha, hd, hs, he, hv, \
      lr, vr, vd, vm, gl, \
      ch, dm, dtm, rm, rs, rsh, sp, {0,0} }

static const hx_preset_t HX_FACTORY[HX_NFACTORY] = {
    /* ============ P00 - P09: CRYSTAL GLASS, BELLS & INHARMONIC MALLETS ============ */
    HXP("K5000 GLASS", HX_CAT_GLASS, HX_SP_GLASS, HX_SP_BELL, 34, +14, 68, 22, 42, 32,
        56, 48, 36, 32,  4, 64, 34, 64,  0, 52, 26, 78, 80,
        34, 42,  6, 0,  0,  2, 28, 58, 58, 82, 46, 78),

    HXP("CRYSTAL RN",  HX_CAT_GLASS, HX_SP_FRACTAL, HX_SP_GLASS, 48, +22, 74, 34, 58, 36,
        64, 54, 42, 44,  0, 62, 18, 68,  0, 44, 18, 84, 84,
        42, 40,  4, 0,  0,  2, 36, 62, 62, 86, 62, 82),

    HXP("SINGING BWL", HX_CAT_GLASS, HX_SP_BELL, HX_SP_CHOIR, 26,   0, 56, 18, 74, 28,
        38, 62, 48, 22, 26, 70, 58, 78, 18, 64, 42, 66, 72,
        22, 34,  8, 0,  0,  1, 22, 66, 68, 92, 54, 80),

    HXP("ICE MARIMBA", HX_CAT_GLASS, HX_SP_MARIMBA, HX_SP_GLASS, 32,  0, 62, 14, 48, 16,
        46, 42, 30, 12,  0, 40,  0, 28,  0, 26,  6, 86, 88,
        32, 40,  0, 0,  0,  1, 24, 48, 44, 70, 32, 62),

    HXP("CELEST HARP", HX_CAT_GLASS, HX_SP_CELLO, HX_SP_FRACTAL, 46, +12, 64, 24, 24, 26,
        52, 44, 32, 26,  0, 66,  8, 62,  0, 48, 16, 82, 84,
        30, 40,  0, 0,  0,  2, 30, 56, 56, 82, 42, 78),

    HXP("TUBULAR GLS", HX_CAT_GLASS, HX_SP_BELL, HX_SP_PRIME, 42, -10, 66, 16, 88, 24,
        58, 56, 38, 16,  0, 72,  8, 74,  0, 58, 14, 88, 82,
        26, 36,  4, 0,  0,  1, 22, 64, 62, 88, 36, 68),

    HXP("MUSIC BOX",   HX_CAT_GLASS, HX_SP_GLASS, HX_SP_PIPE, 22, +24, 72, 10, 54, 14,
        66, 46, 28, 10,  0, 52,  4, 44,  0, 32, 10, 82, 80,
        30, 40,  0, 0,  0,  1, 26, 50, 52, 76, 48, 64),

    HXP("FROZEN CHME", HX_CAT_GLASS, HX_SP_PRIME, HX_SP_GLASS, 52,  +8, 78, 42, 82, 38,
        70, 64, 52, 38,  8, 68, 26, 76,  4, 54, 22, 84, 78,
        28, 38,  6, 0,  0,  2, 34, 66, 66, 90, 74, 86),

    HXP("WOOD MARIMB", HX_CAT_GLASS, HX_SP_MARIMBA, HX_SP_PIPE, 24, -18, 44,  0, 18, 10,
        34, 44, 36,  0,  0, 34,  0, 22,  0, 20,  4, 80, 88,
        28, 40,  0, 0,  0,  0, 14, 44, 32, 56,  0, 44),

    HXP("KALIMBA 32",  HX_CAT_GLASS, HX_SP_MARIMBA, HX_SP_BELL, 36,  -8, 58, 12, 38, 14,
        48, 50, 34, 14,  0, 46,  4, 34,  0, 28,  8, 84, 86,
        30, 40,  0, 0,  0,  1, 26, 52, 44, 68, 20, 58),

    /* ============ P10 - P19: EVOLVING SPECTRAL & FORMANT PADS ============ */
    HXP("SPECTR DAWN", HX_CAT_PAD, HX_SP_CHOIR, HX_SP_GLASS, 44,  +6, 58, 38, 18, 40,
        46, 58, 66, 62, 48, 54, 90, 74, 52, 56, 72, 68, 52,
        26, 36, 10, 0,  0,  2, 30, 68, 66, 90, 56, 86),

    HXP("VOWEL MORPH", HX_CAT_PAD, HX_SP_CHOIR, HX_SP_BRASS, 38,   0, 54, 24,  0, 36,
        42, 74, 84, 72, 38, 48, 90, 68, 44, 52, 74, 64, 48,
        32, 40, 10, 0,  0,  2, 24, 62, 62, 86, 36, 82),

    HXP("AURORA PRSM", HX_CAT_PAD, HX_SP_FRACTAL, HX_SP_CHOIR, 50, +16, 66, 48, 32, 42,
        58, 62, 62, 68, 52, 54, 88, 78, 56, 58, 76, 72, 50,
        24, 34,  8, 0,  0,  2, 36, 72, 70, 92, 78, 90),

    HXP("COMB SWEEPR", HX_CAT_PAD, HX_SP_SAW, HX_SP_FRACTAL, 46,   0, 64, 86,  0, 38,
        50, 52, 46, 56, 34, 46, 90, 66, 38, 50, 76, 62, 46,
        36, 38,  8, 0,  0,  2, 28, 64, 58, 84, 28, 84),

    HXP("CATHEDRL VX", HX_CAT_PAD, HX_SP_CHOIR, HX_SP_ORGAN, 36,  +4, 52, 16,  0, 34,
        38, 68, 74, 36, 46, 50, 92, 76, 48, 52, 78, 58, 44,
        22, 36, 10, 0,  0,  2, 22, 70, 72, 94, 52, 86),

    HXP("LIQUID SILK", HX_CAT_PAD, HX_SP_CELLO, HX_SP_PIPE, 42,  -6, 48, 34,  0, 36,
        36, 56, 58, 52, 50, 52, 90, 72, 54, 54, 70, 60, 48,
        28, 34,  8, 0,  0,  2, 26, 66, 62, 88, 32, 84),

    HXP("SOLAR HRMNX", HX_CAT_PAD, HX_SP_BRASS, HX_SP_GLASS, 48, +10, 62, 54, 26, 44,
        54, 60, 64, 64, 44, 52, 88, 74, 48, 56, 74, 70, 54,
        28, 38, 10, 0,  0,  2, 32, 68, 66, 90, 64, 88),

    HXP("VELVET ORGN", HX_CAT_PAD, HX_SP_ORGAN, HX_SP_CHOIR, 34, +12, 46, 20,  0, 32,
        34, 50, 52, 32, 36, 44, 92, 66, 40, 48, 78, 52, 40,
        26, 38,  8, 0,  0,  2, 18, 60, 58, 84, 24, 76),

    HXP("SHIMMER CLD", HX_CAT_PAD, HX_SP_GLASS, HX_SP_FRACTAL, 54, +20, 70, 44, 44, 42,
        62, 58, 58, 58, 56, 56, 88, 80, 60, 58, 76, 72, 48,
        20, 32,  8, 0,  0,  2, 38, 74, 74, 94, 88, 92),

    HXP("ALIEN CHOIR", HX_CAT_PAD, HX_SP_PRIME, HX_SP_CHOIR, 46,  -8, 58, 66, 52, 44,
        52, 78, 86, 78, 42, 52, 88, 74, 46, 54, 72, 68, 46,
        38, 36, 12, 0,  0,  2, 34, 68, 68, 92, 58, 88),

    /* ============ P20 - P29: ADDITIVE ORGANS, KEYS & ACOUSTIC ============ */
    HXP("DRAWBAR B3",  HX_CAT_KEYS, HX_SP_ORGAN, HX_SP_ORGAN,  0,   0, 58,  0,  0, 22,
        44, 34, 20,  0,  2, 24, 96, 18,  0, 22, 82, 36, 22,
        30, 64, 14, 0,  0,  2,  0, 42, 30, 56,  0, 58),

    HXP("PIPE ORGAN",  HX_CAT_KEYS, HX_SP_ORGAN, HX_SP_FRACTAL, 32, +10, 62,  0,  0, 26,
        50, 36, 24,  0,  8, 28, 96, 32,  8, 30, 86, 30, 18,
        24, 32,  4, 0,  0,  1,  0, 48, 62, 88, 16, 68),

    HXP("GLASS EP",    HX_CAT_KEYS, HX_SP_PIPE, HX_SP_GLASS, 44, +14, 60, 16, 24, 20,
        52, 44, 32, 16,  0, 66, 18, 42,  0, 42, 16, 82, 86,
        32, 40,  6, 0,  0,  1, 18, 54, 42, 68, 22, 58),

    HXP("CLAV HRMNX",  HX_CAT_KEYS, HX_SP_SAW, HX_SP_SQR, 38, -22, 68, 42,  0, 14,
        56, 56, 46,  0,  0, 36,  8, 16,  0, 26, 14, 86, 90,
        30, 40,  0, 0,  0,  0,  8, 34, 18, 40,  0, 34),

    HXP("HARPSICHRD",  HX_CAT_KEYS, HX_SP_SAW, HX_SP_GLASS, 34,  +6, 74, 28,  8, 18,
        62, 48, 36,  0,  0, 48,  8, 20,  0, 34, 24, 78, 44,
        30, 40,  0, 0,  0,  0,  0, 42, 38, 66,  0, 46),

    HXP("BOWED CELO",  HX_CAT_KEYS, HX_SP_CELLO, HX_SP_SAW, 24,  -6, 48, 12,  0, 24,
        36, 52, 48, 18, 30, 36, 90, 44, 34, 40, 74, 58, 68,
        28, 46, 14, 0,  0,  1, 10, 50, 44, 70,  0, 44),

    HXP("CHMBR FLUT",  HX_CAT_KEYS, HX_SP_PIPE, HX_SP_CHOIR, 22, -16, 42,  0,  0, 14,
        34, 48, 38, 12, 18, 28, 88, 34, 22, 32, 70, 54, 72,
        28, 48, 14, 0,  0,  1, 18, 52, 46, 72,  0, 38),

    HXP("KOTO PLUCK",  HX_CAT_KEYS, HX_SP_CELLO, HX_SP_BELL, 34,  +8, 66, 36, 18, 16,
        54, 54, 42, 12,  0, 44,  4, 26,  0, 28, 10, 86, 88,
        30, 42,  4, 0,  0,  0, 22, 54, 42, 68,  0, 50),

    HXP("BRASS HRMX",  HX_CAT_KEYS, HX_SP_BRASS, HX_SP_SAW, 36,  -4, 56,  8,  0, 28,
        42, 46, 40, 12, 14, 38, 86, 36, 20, 42, 62, 74, 76,
        28, 44,  8, 0,  0,  1, 10, 46, 36, 62,  0, 54),

    HXP("WARM FIFTH",  HX_CAT_KEYS, HX_SP_FRACTAL, HX_SP_ORGAN, 40, +16, 52, 22,  0, 32,
        40, 44, 38, 28, 32, 46, 88, 62, 36, 48, 72, 60, 54,
        26, 38,  8, 0,  0,  2, 22, 60, 54, 80, 24, 74),

    /* ============ P30 - P39: MODERN ADDITIVE SYNTH, BASS, SCI-FI & INIT ============ */
    HXP("ADDITIV SW",  HX_CAT_SYNTH, HX_SP_SAW, HX_SP_BRASS, 22,   0, 64, 18,  0, 34,
        48, 42, 34, 28,  4, 38, 86, 36,  6, 38, 64, 70, 64,
        36, 44,  8, 0,  0,  2, 20, 50, 36, 62,  0, 68),

    HXP("HOLLOW SQR",  HX_CAT_SYNTH, HX_SP_SQR, HX_SP_PIPE, 26, -46, 54, 26,  0, 28,
        40, 48, 40, 34,  6, 38, 84, 38,  8, 38, 62, 66, 62,
        34, 44, 10, 0,  0,  2, 24, 54, 38, 64,  0, 62),

    HXP("SUB HRMNX",   HX_CAT_SYNTH, HX_SP_PIPE, HX_SP_SAW, 24, -20, 32,  0,  0, 14,
        20, 44, 36,  0,  0, 42, 66, 22,  0, 28, 26, 68, 74,
        28, 40,  0, 2, 12,  0,  0, 40, 10, 34,  0, 16),

    HXP("FORMNT BSS",  HX_CAT_SYNTH, HX_SP_SAW, HX_SP_CHOIR, 42,  -8, 56, 32,  0, 22,
        38, 74, 82, 48,  0, 38, 54, 20,  0, 26, 24, 84, 86,
        48, 40,  0, 2, 16,  1, 10, 42, 16, 38,  0, 24),

    HXP("PRISM LEAD",  HX_CAT_SYNTH, HX_SP_GLASS, HX_SP_SAW, 46, +12, 72, 44, 16, 30,
        58, 58, 52, 44,  2, 34, 88, 32,  4, 36, 70, 74, 70,
        44, 48, 14, 2, 26,  2, 28, 52, 40, 66, 24, 44),

    HXP("ACID COMB",   HX_CAT_SYNTH, HX_SP_SAW, HX_SP_PRIME, 38,  -6, 70, 92,  0, 22,
        52, 78, 76, 68,  0, 34, 48, 20,  0, 26, 20, 88, 88,
        56, 40,  0, 2, 24,  1, 26, 44, 24, 48,  0, 34),

    HXP("METAL DRNE",  HX_CAT_SYNTH, HX_SP_PRIME, HX_SP_BELL, 48, -12, 62, 64, 76, 48,
        46, 70, 72, 54, 58, 58, 92, 82, 60, 60, 76, 66, 40,
        18, 30, 10, 1, 20,  2, 32, 74, 70, 94, 44, 88),

    HXP("PHASE BELL",  HX_CAT_SYNTH, HX_SP_BELL, HX_SP_FRACTAL, 46, +18, 72, 72, 64, 36,
        60, 66, 62, 66,  4, 66, 28, 72,  0, 48, 22, 86, 82,
        44, 38,  6, 0,  0,  2, 34, 60, 62, 86, 56, 82),

    HXP("FRACTAL PD",  HX_CAT_SYNTH, HX_SP_FRACTAL, HX_SP_PRIME, 44, +14, 64, 58, 36, 40,
        52, 64, 68, 62, 46, 54, 90, 76, 50, 56, 74, 68, 50,
        26, 36,  8, 0,  0,  2, 34, 70, 68, 92, 68, 88),

    HXP("INIT HRMNX",  HX_CAT_SYNTH, HX_SP_ORGAN, HX_SP_SAW, 30,   0, 56,  0,  0, 18,
        50, 36,  0,  0,  2, 34, 86, 32,  2, 36, 64, 54, 56,
        30, 42,  0, 0,  0,  1,  0, 48, 24, 54,  0, 44)
};

#undef HXP
