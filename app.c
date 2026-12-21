/* SPDX-License-Identifier: MPL-2.0 */
/* HARMONIX-32: Kawai K5000-Style 32-Harmonic Additive Synthesizer for M-VAVE FM-1.
 *
 * Crystal Spectral Lab Interface:
 *   - Live 32-bar animated harmonic spectrum analyzer (H1..H32) on HOME, SPEC & FORMANT
 *   - Dual-spectrum morphing across 12 harmonic profiles + Odd/Even, Tilt, Comb, Formant, Stretch
 *   - 40 Factory Presets (P00..P39 in ROM) + 64 Saveable User Slots (U00..U63 in flash)
 *   - Full USB-MIDI, TRS MIDI IN, BLE-MIDI (own stack), USB Audio, velocity + poly aftertouch */

#include "fastmath.h"
#include "hx_dsp.h"
#include "hx_presets.h"

/* ------------------------------------------- Crystal Prism Spectral Lab palette */
#define HX_BG       RGB(13, 15, 21)      /* obsidian studio faceplate */
#define HX_CARD     RGB(23, 27, 36)      /* dark sapphire module card */
#define HX_CARD_HI  RGB(38, 46, 62)      /* active turned card */
#define HX_BORDER   RGB(56, 66, 86)      /* crisp spectral border */
#define HX_SPEC_BG  RGB(10, 13, 19)      /* deep analyzer backdrop */
#define HX_SPEC_GRD RGB(26, 33, 46)      /* subtle analyzer grid */

#define HX_BLUE     RGB(96, 176, 255)    /* crystal sapphire (HOME / H1-H8) */
#define HX_CYAN     RGB(68, 224, 224)    /* prism cyan (SPEC / H9-H18) */
#define HX_VIOLET   RGB(184, 128, 252)   /* formant & shimmer violet (H19-H26) */
#define HX_GOLD     RGB(246, 188, 72)    /* harmonic envelope & sparkle gold (H27-H32) */
#define HX_EMERALD  RGB(76, 226, 154)    /* lush chorus & user bank green */
#define HX_CORAL    RGB(242, 102, 80)    /* stretch / save coral */
#define HX_WHITE    RGB(240, 244, 250)   /* crisp legend white */
#define HX_MUTED    RGB(136, 148, 168)   /* secondary legend */
#define HX_DIM      RGB(72, 82, 98)      /* inactive label */

/* -------------------------------------------------------- flash persistence --- */
#define HX_SET_MAGIC   0x48583031u       /* "HX01" */
#define HX_USER_MAGIC  0x48585531u       /* "HXU1" */
#define HX_USER_HALF   32u
#define HX_TOTAL_SLOTS (HX_NFACTORY + HX_NUSER) /* 104 total (0..39=P00..P39, 40..103=U00..U63) */

typedef struct {
    uint32_t magic;
    int8_t   octave;
    uint8_t  slot;
    uint8_t  midi_ch;
    uint8_t  vel_curve;
    uint8_t  bend_range;
    uint8_t  prs_dest;                   /* 0=OFF, 1=FORMNT, 2=MORPH, 3=VIB */
    uint8_t  ble_off;
    uint8_t  rsv;
} hx_settings_t;

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t count;
    uint32_t rsv;
    hx_preset_t p[HX_USER_HALF];
} hx_user_bank_t;

_Static_assert(sizeof(hx_user_bank_t) <= PLAT_STORE_MAX, "hx_user_bank_t fits in store object");

static hx_settings_t set;
static hx_user_bank_t user_a PLAT_POOL;
static hx_user_bank_t user_b PLAT_POOL;

static hx_preset_t edit_p;
static hx_preset_t saved_copy;
static uint8_t dirty;
static uint8_t comparing;
static uint8_t save_mode;
static uint8_t save_slot;
static uint8_t save_name_idx;

/* -------------------------------------------------------------- UI pages --- */
enum {
    PG_HOME = 0,
    PG_SPEC1,                            /* EDIT 1/2: Spec A, Spec B, Morph, Odd/Even */
    PG_SPEC2,                            /* EDIT 2/2: Tilt, Comb, Stretch, Detune */
    PG_FMT,                              /* SEL     : Formant Freq, Res, Mix, LFO */
    PG_ENV1,                             /* ENV  1/2: Amp Attack, Decay, Sustain, Release */
    PG_ENV2,                             /* ENV  2/2: Hrm Attack, Decay, Sustain, Depth */
    PG_FX1,                              /* FX   1/2: Chorus, Rev Mix, Rev Size, Shimmer */
    PG_FX2,                              /* FX   2/2: Delay Mix, Delay Time, Voice, Spread */
    PG_LFO,                              /* LFO     : LFO Rate, Vib Rate, Vib Depth, Glide */
    PG_GLO,                              /* GLO     : MIDI Ch, Vel Curve, Bend, Pressure Dest */
    PG_COUNT
};

static const char *const PG_NAME[PG_COUNT] = {
    "HOME", "SPEC 1/2", "SPEC 2/2", "FORMANT", "AMP ENV",
    "HRM ENV", "FX 1/2", "FX 2/2", "MOD/VIB", "GLOBAL"
};

static const char *const SPEC_STR[12] = {
    "ORGAN", "SAW", "SQUARE", "BELL", "CHOIR", "BRASS",
    "CELLO", "GLASS", "PIPE", "MARIMB", "PRIME", "FRACTL"
};
static const char *const CAT_STR[4]    = { "GLASS", "PAD", "KEYS", "SYNTH" };
static const char *const CHR_STR[3]    = { "OFF", "SILK", "ENSEM" };
static const char *const VMODE_STR[3]  = { "POLY 6", "UNI 3", "MONO" };
static const char *const VCURVE_STR[3] = { "SOFT", "NORM", "HARD" };
static const char *const PRS_STR[4]    = { "OFF", "FORMNT", "MORPH", "VIB" };

static const char *const USER_NAMES[13] = {
    "(KEEP)", "USER GLASS", "USER BELL", "USER PAD", "USER CHOIR",
    "USER PRISM", "USER ORGAN", "USER KEYS", "USER COMB", "USER HARP",
    "USER BASS", "USER LEAD", "USER CLOUD"
};

static struct {
    uint8_t  page;
    uint8_t  redraw;
    uint32_t keys, btn;
    uint8_t  vel[NKEYS], prs[NKEYS];
    int32_t  key_note[NKEYS];
    uint32_t rec_t;
    uint32_t turned_at[4];
    char     msg[2][24];
    uint32_t msg_until;
    uint32_t cpu_pct;
} ui;

static volatile uint32_t midi_rx_cnt;
static volatile uint8_t  midi_pc_pending;
static volatile uint8_t  midi_pc_val;
static volatile uint8_t  midi_cc_dirty;

/* --------------------------------------------------------- string helpers --- */
static void s_cat(char *d, const char *s)
{
    while (*d) d++;
    while (*s) *d++ = *s++;
    *d = 0;
}

static void s_copy(char *d, const char *s, uint32_t max)
{
    uint32_t i;
    for (i = 0; i + 1u < max && s && s[i]; i++) d[i] = s[i];
    d[i] = 0;
}

static void s_int(int32_t v, char *b)
{
    char t[12];
    int n = 0;
    uint32_t u = (uint32_t)(v < 0 ? -v : v);
    do t[n++] = (char)('0' + u % 10u);
    while ((u /= 10u) && n < 11);
    if (v < 0) *b++ = '-';
    while (n) *b++ = t[--n];
    *b = 0;
}

static void s_signed(int32_t v, char *b)
{
    if (v > 0) { *b++ = '+'; s_int(v, b); }
    else s_int(v, b);
}

static void s_slot_tag(uint32_t slot, char *b)
{
    uint32_t n = (slot < HX_NFACTORY) ? slot : (slot - HX_NFACTORY);
    b[0] = (slot < HX_NFACTORY) ? 'P' : 'U';
    b[1] = (char)('0' + (n / 10u) % 10u);
    b[2] = (char)('0' + n % 10u);
    b[3] = 0;
}

/* ------------------------------------------------------ preset persistence --- */
static hx_preset_t *user_ptr(uint32_t uidx)
{
    uidx &= 63u;
    if (uidx < HX_USER_HALF) return &user_a.p[uidx];
    return &user_b.p[uidx - HX_USER_HALF];
}

static const hx_preset_t *slot_ptr(uint32_t slot)
{
    if (slot < HX_NFACTORY) return &HX_FACTORY[slot];
    return user_ptr(slot - HX_NFACTORY);
}

static void init_user_slot(hx_preset_t *dst, uint32_t uidx)
{
    *dst = HX_FACTORY[HX_NFACTORY - 1u];
    dst->name[0] = 'U'; dst->name[1] = 'S'; dst->name[2] = 'E'; dst->name[3] = 'R';
    dst->name[4] = ' ';
    dst->name[5] = (char)('0' + (uidx / 10u) % 10u);
    dst->name[6] = (char)('0' + uidx % 10u);
    dst->name[7] = 0;
}

static void user_banks_default(void)
{
    uint32_t i;
    user_a.magic = HX_USER_MAGIC; user_a.version = 1u; user_a.count = HX_USER_HALF; user_a.rsv = 0u;
    user_b.magic = HX_USER_MAGIC; user_b.version = 1u; user_b.count = HX_USER_HALF; user_b.rsv = 0u;
    for (i = 0; i < HX_NUSER; i++) init_user_slot(user_ptr(i), i);
}

static void settings_defaults(void)
{
    set.magic = HX_SET_MAGIC;
    set.octave = 0;
    set.slot = 0u;
    set.midi_ch = 0u;
    set.vel_curve = 1u;
    set.bend_range = 2u;
    set.prs_dest = 1u;
    set.ble_off = 0u;
    set.rsv = 0u;
}

static void sanitize_preset(hx_preset_t *p)
{
    p->name[11] = 0;
    if (p->cat > 3u) p->cat = HX_CAT_GLASS;
    if (p->spec_a > 11u) p->spec_a = HX_SP_GLASS;
    if (p->spec_b > 11u) p->spec_b = HX_SP_BELL;
    if (p->morph > 100u) p->morph = 35u;
    if (p->odd_even < -50) p->odd_even = -50;
    if (p->odd_even > 50)  p->odd_even = 50;
    if (p->tilt > 100u) p->tilt = 55u;
    if (p->comb > 100u) p->comb = 0u;
    if (p->stretch > 100u) p->stretch = 0u;
    if (p->detune > 100u) p->detune = 24u;
    if (p->fmt_freq > 100u) p->fmt_freq = 50u;
    if (p->fmt_res > 100u) p->fmt_res = 40u;
    if (p->fmt_mix > 100u) p->fmt_mix = 30u;
    if (p->fmt_lfo > 100u) p->fmt_lfo = 20u;
    if (p->amp_atk > 100u) p->amp_atk = 4u;
    if (p->amp_dec > 100u) p->amp_dec = 50u;
    if (p->amp_sus > 100u) p->amp_sus = 60u;
    if (p->amp_rel > 100u) p->amp_rel = 45u;
    if (p->hrm_atk > 100u) p->hrm_atk = 4u;
    if (p->hrm_dec > 100u) p->hrm_dec = 45u;
    if (p->hrm_sus > 100u) p->hrm_sus = 40u;
    if (p->hrm_env > 100u) p->hrm_env = 65u;
    if (p->hrm_vel > 100u) p->hrm_vel = 65u;
    if (p->lfo_rate > 100u) p->lfo_rate = 30u;
    if (p->vib_rate > 100u) p->vib_rate = 40u;
    if (p->vib_depth > 100u) p->vib_depth = 6u;
    if (p->voice_mode > 2u) p->voice_mode = 0u;
    if (p->glide > 100u) p->glide = 0u;
    if (p->chorus > 2u) p->chorus = 1u;
    if (p->dly_mix > 100u) p->dly_mix = 20u;
    if (p->dly_time > 100u) p->dly_time = 52u;
    if (p->rev_mix > 100u) p->rev_mix = 45u;
    if (p->rev_size > 100u) p->rev_size = 72u;
    if (p->rev_shim > 100u) p->rev_shim = 25u;
    if (p->spread > 100u) p->spread = 65u;
}

static void load_slot(uint32_t slot)
{
    if (slot >= HX_TOTAL_SLOTS) slot = 0u;
    set.slot = (uint8_t)slot;
    edit_p = *slot_ptr(slot);
    sanitize_preset(&edit_p);
    saved_copy = edit_p;
    dirty = 0u;
    comparing = 0u;
    save_mode = 0u;
    hx_dsp_set_preset(&edit_p);
    ui.redraw = 1u;
}

static void store_load_all(void)
{
    uint32_t i;
    if (plat_store_load(OBJ_SETTINGS, &set, sizeof set) != (int)sizeof set || set.magic != HX_SET_MAGIC
        || set.octave < -2 || set.octave > 2 || set.slot >= HX_TOTAL_SLOTS || set.midi_ch > 16u
        || set.vel_curve > 2u || set.bend_range < 1u || set.bend_range > 12u
        || set.prs_dest > 3u || set.ble_off > 1u) {
        settings_defaults();
    }
    user_banks_default();
    if (plat_store_load(OBJ_USER_A, &user_a, sizeof user_a) != (int)sizeof user_a
        || user_a.magic != HX_USER_MAGIC || user_a.count != HX_USER_HALF) {
        user_a.magic = HX_USER_MAGIC; user_a.version = 1u; user_a.count = HX_USER_HALF; user_a.rsv = 0u;
        for (i = 0; i < HX_USER_HALF; i++) init_user_slot(&user_a.p[i], i);
    }
    if (plat_store_load(OBJ_USER_B, &user_b, sizeof user_b) != (int)sizeof user_b
        || user_b.magic != HX_USER_MAGIC || user_b.count != HX_USER_HALF) {
        user_b.magic = HX_USER_MAGIC; user_b.version = 1u; user_b.count = HX_USER_HALF; user_b.rsv = 0u;
        for (i = 0; i < HX_USER_HALF; i++) init_user_slot(&user_b.p[i], HX_USER_HALF + i);
    }
}

int hx_ble_off(void) { return set.ble_off; }

/* ------------------------------------------------------------- MIDI input --- */
static void midi_in_poll(void)
{
    uint32_t pkt;
    int port;
    while (plat_midi_in(&pkt, &port)) {
        uint32_t st = (pkt >> 8) & 0xFFu;
        uint32_t d1 = (pkt >> 16) & 0x7Fu;
        uint32_t d2 = (pkt >> 24) & 0x7Fu;
        uint32_t cmd = st & 0xF0u;
        uint32_t ch = (st & 0x0Fu) + 1u;
        (void)port;

        if (st >= 0xF8u) continue;
        if (set.midi_ch != 0u && ch != set.midi_ch) continue;
        midi_rx_cnt++;

        if (cmd == 0x90u && d2 > 0u) {
            hx_dsp_note_on((int32_t)d1, (uint8_t)d2);
        } else if (cmd == 0x80u || (cmd == 0x90u && d2 == 0u)) {
            hx_dsp_note_off((int32_t)d1);
        } else if (cmd == 0xA0u) {
            hx_dsp_poly_pressure((int32_t)d1, (uint8_t)d2);
        } else if (cmd == 0xD0u) {
            hx_dsp_channel_pressure((uint8_t)d1);
        } else if (cmd == 0xE0u) {
            hx_dsp_pitch_bend(((int32_t)d1 | ((int32_t)d2 << 7)) - 8192);
        } else if (cmd == 0xC0u) {
            if (d1 < HX_TOTAL_SLOTS) {
                midi_pc_val = (uint8_t)d1;
                midi_pc_pending = 1u;
            }
        } else if (cmd == 0xB0u) {
            uint8_t pct = (uint8_t)((d2 * 100u + 63u) / 127u);
            if (d1 == 1u)       hx_dsp_mod_wheel((uint8_t)d2);
            else if (d1 == 64u) hx_dsp_sustain(d2 >= 64u ? 1u : 0u);
            else if (d1 == 120u || d1 == 123u) hx_dsp_all_notes_off();
            else if (d1 == 74u) { edit_p.fmt_freq = pct; midi_cc_dirty = 1u; }
            else if (d1 == 71u) { edit_p.morph    = pct; midi_cc_dirty = 1u; }
            else if (d1 == 73u) { edit_p.stretch  = pct; midi_cc_dirty = 1u; }
            else if (d1 == 72u) { edit_p.comb     = pct; midi_cc_dirty = 1u; }
            else if (d1 == 91u) { edit_p.rev_mix  = pct; midi_cc_dirty = 1u; }
            else if (d1 == 92u) { edit_p.rev_shim = pct; midi_cc_dirty = 1u; }
            if (midi_cc_dirty) hx_dsp_set_preset(&edit_p);
        }
    }
}

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    midi_in_poll();
    hx_dsp_render(lr, n, master_q12);
}

void app_panic(void) { hx_dsp_panic(); }

void app_init(void)
{
    uint32_t i;
    for (i = 0; i < NKEYS; i++) ui.key_note[i] = -1;
    hx_dsp_init();
    store_load_all();
    hx_dsp_set_global(set.bend_range, set.vel_curve, set.prs_dest);
    load_slot(set.slot);
}

/* ----------------------------------------------------------- app_say / TTS --- */
void app_say(const char *a, const char *b)
{
    char t[48];
    s_copy(ui.msg[0], a, 24u);
    s_copy(ui.msg[1], b, 24u);
    ui.msg_until = plat_ms() + 1150u;
    ui.redraw = 1u;
    if (ann_on()) {
        t[0] = 0;
        s_cat(t, ui.msg[0]);
        if (ui.msg[1][0]) { s_cat(t, " "); s_cat(t, ui.msg[1]); }
        ann_say(t, 0, ANN_NOW);
    }
}

static void speak(void)
{
    if (ann_on() && ann_where()) {
        char t[96], tag[6];
        s_slot_tag(set.slot, tag);
        t[0] = 0;
        s_cat(t, "HARMONIX-32 "); s_cat(t, tag); s_cat(t, " ");
        s_cat(t, edit_p.name); s_cat(t, ". "); s_cat(t, PG_NAME[ui.page]);
        ann_say(t, 0, ANN_NOW);
    }
    ann_tick(plat_ms());
}

/* --------------------------------------------------- parameter adjustment --- */
static void apply_edit(const char *lbl, const char *val)
{
    if (comparing) { comparing = 0u; saved_copy = *slot_ptr(set.slot); }
    dirty = 1u;
    hx_dsp_set_preset(&edit_p);
    app_say(lbl, val);
}

static int32_t adj_u8(uint8_t *p, int32_t d, int32_t lo, int32_t hi)
{
    int32_t v = clamp((int32_t)*p + d, lo, hi);
    *p = (uint8_t)v;
    return v;
}

static int32_t adj_i8(int8_t *p, int32_t d, int32_t lo, int32_t hi)
{
    int32_t v = clamp((int32_t)*p + d, lo, hi);
    *p = (int8_t)v;
    return v;
}

static void turn_knob(uint32_t k, int32_t d)
{
    char b[16];
    int32_t v;
    int32_t step = (d > 1 || d < -1) ? d * 2 : d;

    ui.turned_at[k] = plat_ms();

    if (save_mode) {
        if (k == 0u) {
            int32_t ni = (int32_t)save_name_idx + d;
            while (ni < 0) ni += 13;
            while (ni >= 13) ni -= 13;
            save_name_idx = (uint8_t)ni;
            ui.redraw = 1u;
        }
        return;
    }

    switch (ui.page) {
    case PG_HOME:
        if (k == 0u) {
            v = adj_u8(&edit_p.morph, step * 2, 0, 100);
            s_int(v, b); apply_edit("MORPH", b);
        } else if (k == 1u) {
            v = adj_u8(&edit_p.fmt_freq, step * 2, 0, 100);
            if (edit_p.fmt_mix == 0u) edit_p.fmt_mix = 50u;
            s_int(v, b); apply_edit("FORMANT", b);
        } else if (k == 2u) {
            v = adj_u8(&edit_p.stretch, step * 2, 0, 100);
            s_int(v, b); apply_edit("STRETCH", b);
        } else {
            v = adj_u8(&edit_p.rev_mix, step * 2, 0, 100);
            s_int(v, b); apply_edit("REVERB", b);
        }
        break;

    case PG_SPEC1:
        if (k == 0u) {
            v = adj_u8(&edit_p.spec_a, d, 0, 11);
            apply_edit("SPEC A", SPEC_STR[v]);
        } else if (k == 1u) {
            v = adj_u8(&edit_p.spec_b, d, 0, 11);
            apply_edit("SPEC B", SPEC_STR[v]);
        } else if (k == 2u) {
            v = adj_u8(&edit_p.morph, step * 2, 0, 100);
            s_int(v, b); apply_edit("MORPH", b);
        } else {
            v = adj_i8(&edit_p.odd_even, step * 2, -50, 50);
            s_signed(v, b); apply_edit("ODD/EVEN", b);
        }
        break;

    case PG_SPEC2:
        if (k == 0u) {
            v = adj_u8(&edit_p.tilt, step * 2, 0, 100);
            s_int(v, b); apply_edit("TILT", b);
        } else if (k == 1u) {
            v = adj_u8(&edit_p.comb, step * 2, 0, 100);
            s_int(v, b); apply_edit("COMB", b);
        } else if (k == 2u) {
            v = adj_u8(&edit_p.stretch, step * 2, 0, 100);
            s_int(v, b); apply_edit("STRETCH", b);
        } else {
            v = adj_u8(&edit_p.detune, step * 2, 0, 100);
            s_int(v, b); apply_edit("DETUNE", b);
        }
        break;

    case PG_FMT:
        if (k == 0u) {
            v = adj_u8(&edit_p.fmt_freq, step * 2, 0, 100);
            s_int(v, b); apply_edit("FMT FREQ", b);
        } else if (k == 1u) {
            v = adj_u8(&edit_p.fmt_res, step * 2, 0, 100);
            s_int(v, b); apply_edit("FMT RES", b);
        } else if (k == 2u) {
            v = adj_u8(&edit_p.fmt_mix, step * 2, 0, 100);
            s_int(v, b); apply_edit("FMT MIX", b);
        } else {
            v = adj_u8(&edit_p.fmt_lfo, step * 2, 0, 100);
            s_int(v, b); apply_edit("FMT LFO", b);
        }
        break;

    case PG_ENV1:
        if (k == 0u) {
            v = adj_u8(&edit_p.amp_atk, step * 2, 0, 100);
            s_int(v, b); apply_edit("AMP ATK", b);
        } else if (k == 1u) {
            v = adj_u8(&edit_p.amp_dec, step * 2, 0, 100);
            s_int(v, b); apply_edit("AMP DEC", b);
        } else if (k == 2u) {
            v = adj_u8(&edit_p.amp_sus, step * 2, 0, 100);
            s_int(v, b); apply_edit("AMP SUS", b);
        } else {
            v = adj_u8(&edit_p.amp_rel, step * 2, 0, 100);
            s_int(v, b); apply_edit("AMP REL", b);
        }
        break;

    case PG_ENV2:
        if (k == 0u) {
            v = adj_u8(&edit_p.hrm_atk, step * 2, 0, 100);
            s_int(v, b); apply_edit("HRM ATK", b);
        } else if (k == 1u) {
            v = adj_u8(&edit_p.hrm_dec, step * 2, 0, 100);
            s_int(v, b); apply_edit("HRM DEC", b);
        } else if (k == 2u) {
            v = adj_u8(&edit_p.hrm_sus, step * 2, 0, 100);
            s_int(v, b); apply_edit("HRM SUS", b);
        } else {
            v = adj_u8(&edit_p.hrm_env, step * 2, 0, 100);
            s_int(v, b); apply_edit("HRM ENV", b);
        }
        break;

    case PG_FX1:
        if (k == 0u) {
            v = adj_u8(&edit_p.chorus, d, 0, 2);
            apply_edit("CHORUS", CHR_STR[v]);
        } else if (k == 1u) {
            v = adj_u8(&edit_p.rev_mix, step * 2, 0, 100);
            s_int(v, b); apply_edit("REVERB", b);
        } else if (k == 2u) {
            v = adj_u8(&edit_p.rev_size, step * 2, 0, 100);
            s_int(v, b); apply_edit("REV SIZE", b);
        } else {
            v = adj_u8(&edit_p.rev_shim, step * 2, 0, 100);
            s_int(v, b); apply_edit("SHIMMER", b);
        }
        break;

    case PG_FX2:
        if (k == 0u) {
            v = adj_u8(&edit_p.dly_mix, step * 2, 0, 100);
            s_int(v, b); apply_edit("DELAY", b);
        } else if (k == 1u) {
            v = adj_u8(&edit_p.dly_time, step * 2, 0, 100);
            s_int(55 + (v * 303) / 100, b); s_cat(b, "ms");
            apply_edit("DLY TIME", b);
        } else if (k == 2u) {
            v = adj_u8(&edit_p.voice_mode, d, 0, 2);
            hx_dsp_all_notes_off();
            apply_edit("VOICE", VMODE_STR[v]);
        } else {
            v = adj_u8(&edit_p.spread, step * 2, 0, 100);
            s_int(v, b); apply_edit("SPREAD", b);
        }
        break;

    case PG_LFO:
        if (k == 0u) {
            v = adj_u8(&edit_p.lfo_rate, step * 2, 0, 100);
            s_int(v, b); apply_edit("LFO RATE", b);
        } else if (k == 1u) {
            v = adj_u8(&edit_p.vib_rate, step * 2, 0, 100);
            s_int(v, b); apply_edit("VIB RATE", b);
        } else if (k == 2u) {
            v = adj_u8(&edit_p.vib_depth, step * 2, 0, 100);
            s_int(v, b); apply_edit("VIB DPTH", b);
        } else {
            v = adj_u8(&edit_p.glide, step * 2, 0, 100);
            s_int(v, b); apply_edit("GLIDE", b);
        }
        break;

    case PG_GLO:
        if (k == 0u) {
            v = adj_u8(&set.midi_ch, d, 0, 16);
            if (v == 0) app_say("MIDI CH", "OMNI");
            else { s_int(v, b); app_say("MIDI CH", b); }
        } else if (k == 1u) {
            v = adj_u8(&set.vel_curve, d, 0, 2);
            hx_dsp_set_global(set.bend_range, set.vel_curve, set.prs_dest);
            app_say("VEL CRV", VCURVE_STR[v]);
        } else if (k == 2u) {
            v = adj_u8(&set.bend_range, d, 1, 12);
            hx_dsp_set_global(set.bend_range, set.vel_curve, set.prs_dest);
            s_int(v, b); s_cat(b, " ST");
            app_say("BEND", b);
        } else {
            v = adj_u8(&set.prs_dest, d, 0, 3);
            hx_dsp_set_global(set.bend_range, set.vel_curve, set.prs_dest);
            app_say("PRESSURE", PRS_STR[v]);
        }
        break;

    default:
        break;
    }
}

static void save_confirm_write(void)
{
    int rc_p, rc_s;
    char tag[6];
    if (save_name_idx > 0u && save_name_idx < 13u)
        s_copy(edit_p.name, USER_NAMES[save_name_idx], 12u);

    *user_ptr(save_slot) = edit_p;
    set.slot = (uint8_t)(HX_NFACTORY + save_slot);
    saved_copy = edit_p;
    comparing = 0u;
    save_mode = 0u;

    hx_dsp_all_notes_off();
    if (save_slot < HX_USER_HALF)
        rc_p = plat_store_save(OBJ_USER_A, &user_a, sizeof user_a);
    else
        rc_p = plat_store_save(OBJ_USER_B, &user_b, sizeof user_b);
    rc_s = plat_store_save(OBJ_SETTINGS, &set, sizeof set);

    s_slot_tag(set.slot, tag);
    if (rc_p == 0 && rc_s == 0) {
        dirty = 0u;
        app_say("STORED", tag);
    } else {
        app_say("SAVE", "FAILED");
    }
}

/* ----------------------------------------------------------- input handler --- */
static void input(void)
{
    uint32_t keys, btn = plat_buttons(), k;
    int32_t e;

    if (midi_pc_pending) {
        uint8_t pc = midi_pc_val;
        midi_pc_pending = 0u;
        load_slot(pc);
        {
            char tag[6];
            s_slot_tag(pc, tag);
            app_say(tag, edit_p.name);
        }
    }
    if (midi_cc_dirty) {
        midi_cc_dirty = 0u;
        dirty = 1u;
        ui.redraw = 1u;
    }

    touch_poll();
    keys = touch_keys();
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k;
        if ((keys & bit) && !(ui.keys & bit)) {
            uint32_t v = touch_vel(k);
            int32_t note = 53 + (int32_t)k + 12 * set.octave;
            ui.vel[k] = (uint8_t)v;
            ui.prs[k] = 0u;
            ui.key_note[k] = note;
            hx_dsp_note_on(note, (uint8_t)v);
            plat_midi_send(0x09u | (0x90u << 8) | ((uint32_t)note << 16) | (v << 24), TO_USB | TO_BLE);
        } else if (!(keys & bit) && (ui.keys & bit)) {
            int32_t note = ui.key_note[k];
            ui.prs[k] = 0u;
            ui.key_note[k] = -1;
            if (note >= 0) {
                hx_dsp_note_off(note);
                plat_midi_send(0x08u | (0x80u << 8) | ((uint32_t)note << 16), TO_USB | TO_BLE);
            }
        } else if ((keys & bit) && touch_pressure(k) != ui.prs[k]) {
            int32_t note = ui.key_note[k];
            ui.prs[k] = touch_pressure(k);
            if (note >= 0) {
                hx_dsp_poly_pressure(note, ui.prs[k]);
                plat_midi_send(0x0Au | (0xA0u << 8) | ((uint32_t)note << 16) | ((uint32_t)ui.prs[k] << 24),
                               TO_USB | TO_BLE);
            }
            ui.redraw = 1u;
        }
    }

    for (k = 0; k < NB; k++) {
        uint32_t bit = 1u << k;
        if (!(btn & bit) || (ui.btn & bit)) continue;

        if (save_mode && k != B_SAVE) {
            save_mode = 0u;
            app_say("SAVE", "CANCEL");
            continue;
        }

        if (k == B_HOME) {
            ui.page = PG_HOME; ui.msg_until = 0u; ui.redraw = 1u;
        } else if (k == B_EDIT) {
            ui.page = (ui.page == PG_SPEC1) ? PG_SPEC2 : PG_SPEC1;
            ui.msg_until = 0u; ui.redraw = 1u;
        } else if (k == B_SEL) {
            ui.page = PG_FMT; ui.msg_until = 0u; ui.redraw = 1u;
        } else if (k == B_ENV) {
            ui.page = (ui.page == PG_ENV1) ? PG_ENV2 : PG_ENV1;
            ui.msg_until = 0u; ui.redraw = 1u;
        } else if (k == B_FX) {
            ui.page = (ui.page == PG_FX1) ? PG_FX2 : PG_FX1;
            ui.msg_until = 0u; ui.redraw = 1u;
        } else if (k == B_LFO) {
            ui.page = PG_LFO; ui.msg_until = 0u; ui.redraw = 1u;
        } else if (k == B_GLO) {
            ui.page = PG_GLO; ui.msg_until = 0u; ui.redraw = 1u;
        } else if (k == B_OCTDN || k == B_OCTUP) {
            int32_t o = clamp(set.octave + (k == B_OCTUP ? 1 : -1), -2, 2);
            if (o != set.octave) {
                char b[6];
                set.octave = (int8_t)o;
                s_signed(o, b);
                app_say("OCTAVE", b);
            }
        } else if (k == B_PLAY) {
            int on = !hx_dsp_demo_running();
            hx_dsp_demo_toggle(on);
            app_say("DEMO", on ? "PLAY" : "STOP");
        } else if (k == B_ARP) {
            hx_preset_t tmp = edit_p;
            edit_p = saved_copy;
            saved_copy = tmp;
            comparing = (uint8_t)!comparing;
            hx_dsp_set_preset(&edit_p);
            app_say("COMPARE", comparing ? "ORIG" : "EDIT");
        } else if (k == B_SEQ) {
            uint32_t next = (set.slot < HX_NFACTORY)
                          ? (HX_NFACTORY + (set.slot % HX_NUSER))
                          : ((set.slot - HX_NFACTORY) % HX_NFACTORY);
            char tag[6];
            load_slot(next);
            s_slot_tag(next, tag);
            app_say(next < HX_NFACTORY ? "PRESET" : "USER", tag);
        } else if (k == B_SAVE) {
            if (!save_mode) {
                save_mode = 1u;
                save_slot = (set.slot >= HX_NFACTORY) ? (uint8_t)(set.slot - HX_NFACTORY) : 0u;
                save_name_idx = 0u;
                ui.msg_until = 0u;
                ui.redraw = 1u;
            } else {
                save_confirm_write();
            }
        } else if (k == B_REC && FM1B_BLE) {
            ui.rec_t = plat_ms();
        }
    }

    if (FM1B_BLE && ui.rec_t) {
        if ((btn >> B_REC) & 1u) {
            if (plat_ms() - ui.rec_t >= 1000u) {
                ui.rec_t = 0u;
                set.ble_off = (uint8_t)!set.ble_off;
                plat_ble_enable(!set.ble_off);
                plat_store_save(OBJ_SETTINGS, &set, sizeof set);
                app_say("BLUETOOTH", set.ble_off ? "OFF" : "ON");
            }
        } else {
            ui.rec_t = 0u;
            hx_dsp_all_notes_off();
            app_say("VOICES", "MUTED");
        }
    }

    if ((e = plat_enc(EN_PRESET)) != 0) {
        if (save_mode) {
            int32_t s = (int32_t)save_slot + e;
            while (s < 0) s += (int32_t)HX_NUSER;
            while (s >= (int32_t)HX_NUSER) s -= (int32_t)HX_NUSER;
            save_slot = (uint8_t)s;
            ui.redraw = 1u;
        } else {
            int32_t idx = (int32_t)set.slot + e;
            while (idx < 0) idx += (int32_t)HX_TOTAL_SLOTS;
            while (idx >= (int32_t)HX_TOTAL_SLOTS) idx -= (int32_t)HX_TOTAL_SLOTS;
            load_slot((uint32_t)idx);
            {
                char tag[6];
                s_slot_tag((uint32_t)idx, tag);
                app_say(tag, edit_p.name);
            }
        }
    }

    if ((e = plat_enc(EN_SELECT)) != 0) {
        if (!save_mode) {
            int32_t pg = (int32_t)ui.page + e;
            while (pg < 0) pg += PG_COUNT;
            while (pg >= PG_COUNT) pg -= PG_COUNT;
            ui.page = (uint8_t)pg;
            ui.msg_until = 0u;
            ui.redraw = 1u;
        }
    }

    if ((e = plat_enc(EN_ALGO)) != 0) {
        if (!save_mode) {
            int32_t v = adj_u8(&edit_p.spec_a, e, 0, 11);
            apply_edit("SPEC A", SPEC_STR[v]);
        }
    }

    for (k = 0; k < 4u; k++) {
        if ((e = plat_enc((int)(EN_K1 + k))) != 0) turn_knob(k, e);
    }

    if (keys != ui.keys || btn != ui.btn) ui.redraw = 1u;
    ui.keys = keys;
    ui.btn = btn;

    {
        uint32_t bleds = 0u;
        if (ui.page == PG_HOME) bleds |= 1u << B_HOME;
        else if (ui.page == PG_SPEC1 || ui.page == PG_SPEC2) bleds |= 1u << B_EDIT;
        else if (ui.page == PG_FMT) bleds |= 1u << B_SEL;
        else if (ui.page == PG_ENV1 || ui.page == PG_ENV2) bleds |= 1u << B_ENV;
        else if (ui.page == PG_FX1  || ui.page == PG_FX2)  bleds |= 1u << B_FX;
        else if (ui.page == PG_LFO) bleds |= 1u << B_LFO;
        else if (ui.page == PG_GLO) bleds |= 1u << B_GLO;
        if (dirty || save_mode) bleds |= 1u << B_SAVE;
        if (comparing) bleds |= 1u << B_ARP;
        if (set.slot >= HX_NFACTORY) bleds |= 1u << B_SEQ;
        if (hx_dsp_demo_running()) bleds |= 1u << B_PLAY;
        plat_play_red(0);
        plat_glow(1);
        plat_leds(bleds | btn, keys);
    }
}

void app_input_only(void) { input(); }

/* ----------------------------------------------------------- UI drawing --- */

static void draw_card(int32_t x, int32_t y, int32_t w, int32_t h,
                      const char *ktag, const char *label, const char *val,
                      int32_t pct, int lit, uint16_t accent)
{
    uint16_t bg = lit ? HX_CARD_HI : HX_CARD;
    uint16_t br = lit ? accent : HX_BORDER;
    int32_t bw = w - 10;
    int32_t fill = (clamp(pct, 0, 100) * bw) / 100;
    int compact = (w < 80);

    cv_rect(x, y, w, h, br);
    cv_rect(x + 1, y + 1, w - 2, h - 2, bg);
    cv_rect(x + 1, y + 1, w - 2, compact ? 14 : 15, lit ? accent : RGB(31, 37, 50));

    if (compact) {
        cv_text(x + 3, y + 2, &FONT_T, ktag, lit ? C_BLACK : accent);
        cv_text(x + 14, y + 2, &FONT_T, label, lit ? C_BLACK : HX_WHITE);
        cv_text(x + (w - text_w(&FONT_B, val)) / 2, y + 21, &FONT_B, val, C_WHITE);
    } else {
        cv_text(x + 5, y + 2, &FONT_XS, ktag, lit ? C_BLACK : accent);
        cv_text(x + 25, y + 2, &FONT_XS, label, lit ? C_BLACK : HX_WHITE);
        cv_text(x + (w - text_w(&FONT_B, val)) / 2, y + 20, &FONT_B, val, C_WHITE);
    }

    cv_rect(x + 5, y + h - 8, bw, 4, HX_BG);
    if (fill > 0) cv_rect(x + 5, y + h - 8, fill, 4, accent);
}

/* Live 32-Bar Animated Harmonic Spectrum Analyzer (H1 .. H32!) */
static void draw_harmonics(int32_t x, int32_t y, int32_t w, int32_t h, const hx_meter_t *m, int show_hdr)
{
    uint32_t i;
    int32_t base = y + h - 4;
    int32_t max_h = h - (show_hdr ? 20 : 8);
    if (max_h < 10) max_h = 10;

    cv_rect(x, y, w, h, HX_BORDER);
    cv_rect(x + 1, y + 1, w - 2, h - 2, HX_SPEC_BG);
    cv_rect(x + 4, base, w - 8, 1, HX_SPEC_GRD);
    cv_rect(x + 4, base - max_h / 2, w - 8, 1, HX_SPEC_GRD);

    for (i = 0; i < HX_NHARM; i++) {
        int32_t bx = x + 4 + (int32_t)i * 7;
        int32_t bh = ((int32_t)m->harm_bar[i] * max_h) / 255;
        uint16_t col = (i < 8u)  ? HX_BLUE
                     : (i < 18u) ? HX_CYAN
                     : (i < 26u) ? HX_VIOLET : HX_GOLD;
        if (bh < 2) bh = 2;
        cv_rect(bx, base - bh, 5, bh, col);
        cv_rect(bx, base - bh, 5, 2, C_WHITE);
    }

    if (show_hdr) {
        char sp[24];
        sp[0] = 0;
        s_cat(sp, SPEC_STR[edit_p.spec_a]);
        s_cat(sp, ">");
        s_cat(sp, SPEC_STR[edit_p.spec_b]);
        cv_text(x + 6, y + 3, &FONT_T, "32-HARM", HX_BLUE);
        cv_text(x + 56, y + 3, &FONT_T, sp, HX_CYAN);

        if (edit_p.stretch > 0u)
            cv_text(x + w - 42, y + 3, &FONT_T, "STRCH", HX_CORAL);
        else if (edit_p.comb > 0u)
            cv_text(x + w - 36, y + 3, &FONT_T, "COMB", HX_GOLD);
    }
}

static void draw(void)
{
    hx_meter_t m;
    uint32_t i, now = plat_ms();
    char b0[16], b1[16], b2[16], b3[16];
    char tag[6];
    int lit[4];

    hx_dsp_get_meter(&m);
    for (i = 0; i < 4u; i++)
        lit[i] = (ui.turned_at[i] && now - ui.turned_at[i] < 450u) ? 1 : 0;

    /* ===== TOP HEADER (240 x 50) ===== */
    cv_begin(240, 50, HX_BG);
    cv_text(6, 2, &FONT_XS, "HARMONIX-32", HX_BLUE);
    if (hx_dsp_demo_running())
        cv_text(90, 2, &FONT_T, "DEMO", HX_EMERALD);
    else if (comparing)
        cv_text(90, 2, &FONT_T, "CMP", HX_GOLD);
    else if (FM1B_BLE)
        cv_text(90, 2, &FONT_T, "BLE", plat_ble_connected() ? HX_CYAN : HX_DIM);

    {
        const char *pt = save_mode ? "SAVE PATCH" : PG_NAME[ui.page];
        int32_t pw = text_w(&FONT_T, pt) + 8;
        uint16_t pc = save_mode ? HX_CORAL
                    : (ui.page == PG_HOME) ? HX_BLUE
                    : (ui.page == PG_SPEC1 || ui.page == PG_SPEC2) ? HX_CYAN
                    : (ui.page == PG_FMT) ? HX_VIOLET
                    : (ui.page == PG_ENV1 || ui.page == PG_ENV2) ? HX_GOLD
                    : (ui.page == PG_FX1  || ui.page == PG_FX2)  ? HX_EMERALD : HX_WHITE;
        cv_rect(234 - pw, 2, pw, 13, pc);
        cv_text(234 - pw + 4, 3, &FONT_T, pt, C_BLACK);
    }

    cv_rect(4, 18, 232, 1, HX_BLUE);

    cv_rect(4, 21, 232, 27, HX_CARD);
    if (now < ui.msg_until) {
        int32_t x = cv_text(10, 26, &FONT_B, ui.msg[0], HX_WHITE);
        cv_text(x + 8, 26, &FONT_B, ui.msg[1], HX_CYAN);
    } else {
        uint16_t bcol = (set.slot < HX_NFACTORY) ? HX_BLUE : HX_EMERALD;
        s_slot_tag(set.slot, tag);
        cv_rect(7, 24, 34, 21, bcol);
        cv_text(11, 27, &FONT_XS, tag, C_BLACK);
        {
            int32_t x = cv_text(47, 26, &FONT_B, edit_p.name, C_WHITE);
            if (dirty) cv_text(x + 3, 26, &FONT_B, "*", HX_CORAL);
        }
        {
            const char *ct = (set.slot >= HX_NFACTORY) ? "USER" : CAT_STR[edit_p.cat];
            uint16_t cc = (set.slot >= HX_NFACTORY) ? HX_EMERALD
                        : (edit_p.cat == HX_CAT_GLASS) ? HX_CYAN
                        : (edit_p.cat == HX_CAT_PAD) ? HX_VIOLET
                        : (edit_p.cat == HX_CAT_KEYS) ? HX_GOLD : HX_BLUE;
            int32_t cw = text_w(&FONT_T, ct) + 8;
            cv_rect(232 - cw, 27, cw, 14, HX_BG);
            cv_text(232 - cw + 4, 28, &FONT_T, ct, cc);
        }
    }
    cv_blit(0, 0);

    /* ===== MAIN WORKSPACE (240 x 136, y=50) ===== */
    cv_begin(240, 136, HX_BG);

    if (save_mode) {
        char utag[6];
        s_slot_tag(HX_NFACTORY + save_slot, utag);
        cv_rect(8, 4, 224, 128, HX_BLUE);
        cv_rect(9, 5, 222, 126, HX_CARD);
        cv_text(18, 12, &FONT_B, "SAVE USER PATCH", HX_BLUE);
        cv_text(18, 36, &FONT_XS, "SLOT (PRESET KNOB):", HX_MUTED);
        cv_rect(18, 52, 46, 22, HX_EMERALD);
        cv_text(27, 56, &FONT_B, utag, C_BLACK);
        cv_text(72, 56, &FONT_B, user_ptr(save_slot)->name, HX_WHITE);
        cv_text(18, 82, &FONT_XS, "NAME (K1):", HX_MUTED);
        cv_text(90, 82, &FONT_XS, save_name_idx == 0u ? edit_p.name : USER_NAMES[save_name_idx], HX_CYAN);
        cv_rect(18, 104, 204, 22, HX_BLUE);
        cv_text(18 + (204 - text_w(&FONT_XS, "PRESS SAVE TO STORE")) / 2, 108,
                &FONT_XS, "PRESS SAVE TO STORE", C_BLACK);
    } else if (ui.page == PG_HOME) {
        draw_harmonics(6, 3, 228, 68, &m, 1);
        s_int(edit_p.morph, b0);
        s_int(edit_p.fmt_freq, b1);
        s_int(edit_p.stretch, b2);
        s_int(edit_p.rev_mix, b3);
        draw_card(6,   75, 54, 57, "1", "MRP", b0, edit_p.morph,    lit[0], HX_CYAN);
        draw_card(64,  75, 54, 57, "2", "FMT", b1, edit_p.fmt_freq, lit[1], HX_VIOLET);
        draw_card(122, 75, 54, 57, "3", "STR", b2, edit_p.stretch,  lit[2], HX_CORAL);
        draw_card(180, 75, 54, 57, "4", "REV", b3, edit_p.rev_mix,  lit[3], HX_GOLD);
    } else if (ui.page == PG_SPEC1) {
        draw_harmonics(6, 2, 228, 30, &m, 0);
        s_int(edit_p.morph, b2);
        s_signed(edit_p.odd_even, b3);
        draw_card(6,   36, 112, 47, "K1", "SPEC A",   SPEC_STR[edit_p.spec_a], (int32_t)edit_p.spec_a * 9, lit[0], HX_BLUE);
        draw_card(122, 36, 112, 47, "K2", "SPEC B",   SPEC_STR[edit_p.spec_b], (int32_t)edit_p.spec_b * 9, lit[1], HX_CYAN);
        draw_card(6,   87, 112, 47, "K3", "MORPH",    b2, edit_p.morph, lit[2], HX_CYAN);
        draw_card(122, 87, 112, 47, "K4", "ODD/EVEN", b3, (int32_t)edit_p.odd_even + 50, lit[3], HX_GOLD);
    } else if (ui.page == PG_SPEC2) {
        draw_harmonics(6, 2, 228, 30, &m, 0);
        s_int(edit_p.tilt, b0);
        s_int(edit_p.comb, b1);
        s_int(edit_p.stretch, b2);
        s_int(edit_p.detune, b3);
        draw_card(6,   36, 112, 47, "K1", "TILT",    b0, edit_p.tilt,    lit[0], HX_BLUE);
        draw_card(122, 36, 112, 47, "K2", "COMB",    b1, edit_p.comb,    lit[1], HX_GOLD);
        draw_card(6,   87, 112, 47, "K3", "STRETCH", b2, edit_p.stretch, lit[2], HX_CORAL);
        draw_card(122, 87, 112, 47, "K4", "DETUNE",  b3, edit_p.detune,  lit[3], HX_EMERALD);
    } else if (ui.page == PG_FMT) {
        draw_harmonics(6, 2, 228, 30, &m, 0);
        s_int(edit_p.fmt_freq, b0);
        s_int(edit_p.fmt_res,  b1);
        s_int(edit_p.fmt_mix,  b2);
        s_int(edit_p.fmt_lfo,  b3);
        draw_card(6,   36, 112, 47, "K1", "FMT FREQ", b0, edit_p.fmt_freq, lit[0], HX_VIOLET);
        draw_card(122, 36, 112, 47, "K2", "FMT RES",  b1, edit_p.fmt_res,  lit[1], HX_VIOLET);
        draw_card(6,   87, 112, 47, "K3", "FMT MIX",  b2, edit_p.fmt_mix,  lit[2], HX_CYAN);
        draw_card(122, 87, 112, 47, "K4", "FMT LFO",  b3, edit_p.fmt_lfo,  lit[3], HX_GOLD);
    } else if (ui.page == PG_ENV1) {
        s_int(edit_p.amp_atk, b0); s_int(edit_p.amp_dec, b1);
        s_int(edit_p.amp_sus, b2); s_int(edit_p.amp_rel, b3);
        draw_card(6,   6, 112, 59, "K1", "AMP ATK", b0, edit_p.amp_atk, lit[0], HX_GOLD);
        draw_card(122, 6, 112, 59, "K2", "AMP DEC", b1, edit_p.amp_dec, lit[1], HX_GOLD);
        draw_card(6,  70, 112, 59, "K3", "AMP SUS", b2, edit_p.amp_sus, lit[2], HX_GOLD);
        draw_card(122,70, 112, 59, "K4", "AMP REL", b3, edit_p.amp_rel, lit[3], HX_GOLD);
    } else if (ui.page == PG_ENV2) {
        s_int(edit_p.hrm_atk, b0); s_int(edit_p.hrm_dec, b1);
        s_int(edit_p.hrm_sus, b2); s_int(edit_p.hrm_env, b3);
        draw_card(6,   6, 112, 59, "K1", "HRM ATK", b0, edit_p.hrm_atk, lit[0], HX_CYAN);
        draw_card(122, 6, 112, 59, "K2", "HRM DEC", b1, edit_p.hrm_dec, lit[1], HX_CYAN);
        draw_card(6,  70, 112, 59, "K3", "HRM SUS", b2, edit_p.hrm_sus, lit[2], HX_CYAN);
        draw_card(122,70, 112, 59, "K4", "HRM ENV", b3, edit_p.hrm_env, lit[3], HX_VIOLET);
    } else if (ui.page == PG_FX1) {
        s_int(edit_p.rev_mix, b1); s_int(edit_p.rev_size, b2); s_int(edit_p.rev_shim, b3);
        draw_card(6,   6, 112, 59, "K1", "CHORUS",   CHR_STR[edit_p.chorus], (int32_t)edit_p.chorus * 50, lit[0], HX_EMERALD);
        draw_card(122, 6, 112, 59, "K2", "REVERB",   b1, edit_p.rev_mix,  lit[1], HX_VIOLET);
        draw_card(6,  70, 112, 59, "K3", "REV SIZE", b2, edit_p.rev_size, lit[2], HX_VIOLET);
        draw_card(122,70, 112, 59, "K4", "SHIMMER",  b3, edit_p.rev_shim, lit[3], HX_CYAN);
    } else if (ui.page == PG_FX2) {
        s_int(edit_p.dly_mix, b0);
        s_int(55 + ((int32_t)edit_p.dly_time * 303) / 100, b1); s_cat(b1, "ms");
        s_int(edit_p.spread, b3);
        draw_card(6,   6, 112, 59, "K1", "DELAY",    b0, edit_p.dly_mix,  lit[0], HX_BLUE);
        draw_card(122, 6, 112, 59, "K2", "DLY TIME", b1, edit_p.dly_time, lit[1], HX_BLUE);
        draw_card(6,  70, 112, 59, "K3", "VOICE",    VMODE_STR[edit_p.voice_mode], (int32_t)edit_p.voice_mode * 50, lit[2], HX_GOLD);
        draw_card(122,70, 112, 59, "K4", "SPREAD",   b3, edit_p.spread,   lit[3], HX_EMERALD);
    } else if (ui.page == PG_LFO) {
        s_int(edit_p.lfo_rate, b0); s_int(edit_p.vib_rate, b1);
        s_int(edit_p.vib_depth, b2); s_int(edit_p.glide, b3);
        draw_card(6,   6, 112, 59, "K1", "LFO RATE", b0, edit_p.lfo_rate,  lit[0], HX_CYAN);
        draw_card(122, 6, 112, 59, "K2", "VIB RATE", b1, edit_p.vib_rate,  lit[1], HX_GOLD);
        draw_card(6,  70, 112, 59, "K3", "VIB DPTH", b2, edit_p.vib_depth, lit[2], HX_CORAL);
        draw_card(122,70, 112, 59, "K4", "GLIDE",    b3, edit_p.glide,     lit[3], HX_EMERALD);
    } else {
        if (set.midi_ch == 0u) s_copy(b0, "OMNI", 8u); else s_int(set.midi_ch, b0);
        s_int(set.bend_range, b2); s_cat(b2, " ST");
        draw_card(6,   6, 112, 59, "K1", "MIDI CH",  b0, (int32_t)set.midi_ch * 6, lit[0], HX_BLUE);
        draw_card(122, 6, 112, 59, "K2", "VEL CRV",  VCURVE_STR[set.vel_curve], (int32_t)set.vel_curve * 50, lit[1], HX_GOLD);
        draw_card(6,  70, 112, 59, "K3", "BEND RNG", b2, (int32_t)set.bend_range * 8, lit[2], HX_CYAN);
        draw_card(122,70, 112, 59, "K4", "PRESSURE", PRS_STR[set.prs_dest], (int32_t)set.prs_dest * 33, lit[3], HX_VIOLET);
    }
    cv_blit(0, 50);

    /* ===== BOTTOM TAB BAR + KEYBOARD + TELEMETRY (240 x 54, y=186) ===== */
    cv_begin(240, 54, HX_BG);
    cv_rect(0, 0, 240, 1, HX_BORDER);
    {
        static const char *const TABS[5] = { "HOME", "EDIT:SPC", "SEL:FMT", "ENV:HRM", "FX:SHM" };
        static const uint16_t TCOL[5]    = { HX_BLUE, HX_CYAN, HX_VIOLET, HX_GOLD, HX_EMERALD };
        int active_tab = (ui.page == PG_HOME) ? 0
                       : (ui.page == PG_SPEC1 || ui.page == PG_SPEC2) ? 1
                       : (ui.page == PG_FMT) ? 2
                       : (ui.page == PG_ENV1 || ui.page == PG_ENV2) ? 3
                       : (ui.page == PG_FX1  || ui.page == PG_FX2)  ? 4 : -1;
        for (i = 0; i < 5u; i++) {
            int32_t tx = 4 + (int32_t)i * 47;
            int on = ((int)i == active_tab);
            cv_rect(tx, 3, 44, 16, on ? TCOL[i] : HX_CARD);
            cv_rect(tx, 3, 44, 2,  TCOL[i]);
            cv_text(tx + (44 - text_w(&FONT_T, TABS[i])) / 2, 6, &FONT_T, TABS[i], on ? C_BLACK : HX_WHITE);
        }
    }

    {
        static const uint8_t WK[16] = PLAT_WHITE_KEYS;
        static const uint8_t BK[11] = PLAT_BLACK_KEYS;
        static const uint8_t AT[11] = { 0, 1, 2, 4, 5, 7, 8, 9, 11, 12, 14 };
        for (i = 0; i < 16u; i++) {
            int on = (ui.keys >> WK[i]) & 1u;
            cv_rect(8 + (int32_t)i * 14, 27, 12, 9, on ? HX_BLUE : HX_CARD);
        }
        for (i = 0; i < 11u; i++) {
            int on = (ui.keys >> BK[i]) & 1u;
            cv_rect(8 + (int32_t)AT[i] * 14 + 8, 22, 10, 6, on ? HX_VIOLET : HX_BORDER);
        }
    }

    cv_text(6, 40, &FONT_XS, "OCT", HX_MUTED);
    s_signed(set.octave, b0);
    cv_text(30, 40, &FONT_XS, b0, HX_BLUE);

    cv_text(58, 40, &FONT_XS, VMODE_STR[edit_p.voice_mode], HX_CYAN);

    cv_text(116, 40, &FONT_XS, "CPU", HX_MUTED);
    s_int((int32_t)ui.cpu_pct, b1); s_cat(b1, "%");
    cv_text(140, 40, &FONT_XS, b1, ui.cpu_pct > 75u ? HX_CORAL : HX_EMERALD);

    cv_text(178, 40, &FONT_XS, "VOL", HX_MUTED);
    s_int((int32_t)(plat_master() * 100u / 4096u), b2); s_cat(b2, "%");
    cv_text(204, 40, &FONT_XS, b2, HX_WHITE);
    cv_blit(0, 186);
}

void app_ui_init(void)
{
    touch_on(1);
    lcd_fill(0, 0, 240, 240, HX_BG);
    ui.redraw = 1u;
}

void app_frame(void)
{
    static uint32_t last_pct, last_ble, last_midi, last_anim_t;
    uint32_t i, now = plat_ms(), pct = plat_master() * 100u / 4096u;
    uint32_t ble_st = (uint32_t)plat_ble_connected();

    input();
    speak();

    for (i = 0; i < 4u; i++) {
        if (ui.turned_at[i] && now - ui.turned_at[i] >= 450u) {
            ui.turned_at[i] = 0u;
            ui.redraw = 1u;
        }
    }

    if (now - last_anim_t >= 66u) {
        last_anim_t = now;
        ui.cpu_pct = plat_cpu_pct();
        if (ui.page <= PG_FMT || hx_dsp_demo_running())
            ui.redraw = 1u;
    }

    if (midi_rx_cnt != last_midi || pct != last_pct || ble_st != last_ble
        || (ui.msg_until && now >= ui.msg_until)) {
        last_midi = midi_rx_cnt;
        last_pct = pct;
        last_ble = ble_st;
        if (now >= ui.msg_until) ui.msg_until = 0u;
        ui.redraw = 1u;
    }

    if (ui.redraw) {
        ui.redraw = 0u;
        draw();
    }
}

int app_file_busy(void) { return hx_dsp_demo_running(); }

void app_file_changed(uint32_t obj)
{
    if (obj == OBJ_SETTINGS || obj == OBJ_USER_A || obj == OBJ_USER_B) {
        store_load_all();
        hx_dsp_set_global(set.bend_range, set.vel_curve, set.prs_dest);
        load_slot(set.slot);
    }
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    hx_meter_t m;
    hx_dsp_get_meter(&m);
    if (!strcmp(what, "slot"))         *got = (int)set.slot;
    else if (!strcmp(what, "page"))    *got = (int)ui.page;
    else if (!strcmp(what, "voices"))  *got = (int)m.active_count;
    else if (!strcmp(what, "morph"))   *got = (int)edit_p.morph;
    else if (!strcmp(what, "stretch")) *got = (int)edit_p.stretch;
    else if (!strcmp(what, "comb"))    *got = (int)edit_p.comb;
    else if (!strcmp(what, "shimmer")) *got = (int)edit_p.rev_shim;
    else if (!strcmp(what, "dirty"))   *got = (int)dirty;
    else if (!strcmp(what, "demo"))    *got = hx_dsp_demo_running();
    else if (!strcmp(what, "savemode"))*got = (int)save_mode;
    else return 0;
    return 1;
}
#endif
