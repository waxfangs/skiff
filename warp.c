/* SKIFF - WARP: the right stick as a Kaoss-style pad over the whole sound.
 *
 * TAPE (left/right): every sample goes into a long ring buffer; a read head
 * follows it at a variable speed. Slower than 1 and it falls behind (the
 * sound stretches and drops in pitch, like a tape winding down). Faster than
 * 1 and it would overtake the present, so it hops back a short way and
 * crossfades (the sound rises, with a gentle granular shimmer). Let go and
 * the head speeds up just enough to catch up, then locks to normal again.
 *
 * TEXTURE (up/down): up feeds a diffuser with a little feedback (a soft
 * wash); down closes a resonant lowpass. Centred, both mix out smoothly.
 *
 * The other modes share that ring buffer, so STUTTER and SCRUB can freeze what
 * was just played. They cross in and out with `act`, how far the stick is in. */
#include <math.h>
#include <stdio.h>
#include "warp.h"
#include "dsp.h"

#define WN (1 << 19)                 /* the tape: about 11 seconds at 48 kHz */
#define SCRUB_S 3.f                  /* SCRUB reaches this far back */

static float sr = 48000.f;
static int ready;

/* ---- the stick ---- */
static volatile float tx, ty;        /* where it is */
static float xs, ys;                 /* smoothed */
static float kx, ky;

/* ---- modes ---- */
static const char *MODE_NAME[WARP_MODES] = { "TAPE", "FILTER", "STUTTER", "DUB", "SCRUB", "PITCH" };
static volatile int mode_req;
static int mode, mode_next = -1;
static float mode_fade = 1.f;        /* 1 = fully the current mode; dips to 0 while switching */
static float act;                    /* every mode but TAPE: how much of its sound is in (0 = dry) */

/* ---- the tape ---- */
static Delay tl, tr;
static double lag, lag_old;          /* TAPE: how far behind the present each head reads, in samples */
static float fade = 1.f;             /* 0 -> 1: crossfading from the old head to the new one */
static float fade_step, fade_rate;
static float spd = 1.f;              /* the tape speed now */
static int engaged;                  /* STUTTER / SCRUB: holding a frozen sound */
static unsigned anchor;              /* where on the tape it ends */
static int since;                    /* samples taped since then */
static float tape_g = 1.f;           /* 0 = taping is paused, so it isn't recorded over */

/* ---- TAPE: the wash and the dark filter ---- */
#define NAP 4
static Allpass apl[NAP], apr[NAP];
static Delay fbl, fbr;
static int fb_len_l, fb_len_r;
static float damp_l, damp_r, damp_k;
static float ysw, kwash_down;        /* how much wash; it lets go slowly, so its tail isn't cut */
static int wash_dirty;
static Svf lp_l, lp_r;
static float dark_mix;
static int dark_cnt;

/* ---- the others ---- */
static Svf fl_l, fl_r, fh_l, fh_r;   /* FILTER: a lowpass, then a highpass */
static float fl_hz;
static int fl_cnt;
static double st_ph;                 /* STUTTER: where in the repeat */
static float st_len;
static Delay dub_l, dub_r;           /* DUB */
static float dub_t, dub_lp_l, dub_lp_r;
static float dub_send, dub_lv;       /* what's let in / how loud the echoes still are */
static float gr_ph[2], gr_pos[2];    /* SCRUB: two overlapping grains */
static float sc_back;
static Rng rng;
static PitchShift ps_l, ps_r, ps_hl, ps_hr;   /* PITCH, and its shimmer */
static float ps_semi;

const char *warp_mode_name(int m) { return m >= 0 && m < WARP_MODES ? MODE_NAME[m] : ""; }
void warp_set_mode(int m) { if (m >= 0 && m < WARP_MODES) mode_req = m; }
int warp_mode(void) { return mode_req; }

static int ms(float m) { return (int)(m * sr / 1000.f); }
static float follow(float seconds) { return 1.f - expf(-1.f / (seconds * sr)); }   /* a one-pole that takes this long */

void warp_init(float rate)
{
    sr = rate;
    ready = delay_init(&tl, WN) && delay_init(&tr, WN);
    static const float LL[NAP] = { 7.23f, 9.60f, 12.77f, 17.77f }, LR[NAP] = { 7.77f, 10.15f, 13.35f, 18.35f };
    for (int i = 0; i < NAP; i++) {
        apl[i].len = ms(LL[i]); apr[i].len = ms(LR[i]);
        ready = ready && delay_init(&apl[i].d, apl[i].len + 4) && delay_init(&apr[i].d, apr[i].len + 4);
    }
    fb_len_l = ms(113.f); fb_len_r = ms(131.f);
    ready = ready && delay_init(&fbl, fb_len_l + 4) && delay_init(&fbr, fb_len_r + 4);
    ready = ready && delay_init(&dub_l, (int)sr) && delay_init(&dub_r, (int)sr);
    ready = ready && pitch_init(&ps_l, 0.06f * sr) && pitch_init(&ps_r, 0.06f * sr)
                  && pitch_init(&ps_hl, 0.05f * sr) && pitch_init(&ps_hr, 0.05f * sr);
    kx = follow(0.06f);
    ky = follow(0.08f);
    kwash_down = follow(0.35f);
    damp_k = onepole_coef(3500.f, sr);
    rng_seed(&rng, 777);
    dub_t = 0.3f * sr;
    fade_step = 1.f / (0.015f * sr);
    fade_rate = fade_step;
    svf_set(&lp_l, 18000.f, 0.f, sr);
    svf_set(&lp_r, 18000.f, 0.f, sr);
}

void warp_set(float x, float y)
{
    tx = clampf(x, -1.f, 1.f);
    ty = clampf(y, -1.f, 1.f);
}

int warp_busy(void)
{
    if (fabsf(xs) > 0.01f) return 1;
    if (mode == WARP_TAPE) return lag > 1.0 || fade < 1.f || ysw > 0.01f || dark_mix > 0.01f;
    return act > 0.01f || (mode == WARP_DUB && dub_lv > 0.001f);
}

void warp_readout(char *b, int n)
{
    switch (mode) {
    case WARP_TAPE: snprintf(b, n, "%.2fX", spd); break;
    case WARP_FILTER:
        if (fabsf(xs) < 0.05f) snprintf(b, n, "OPEN");
        else snprintf(b, n, "%s %d", xs < 0.f ? "LOW" : "HIGH", (int)fl_hz);
        break;
    case WARP_STUTTER: snprintf(b, n, "%dMS", (int)(st_len * 1000.f / sr)); break;
    case WARP_DUB: snprintf(b, n, "%dMS", (int)(dub_t * 1000.f / sr)); break;
    case WARP_SCRUB: if (engaged) snprintf(b, n, "%.1fS BACK", sc_back / sr); else snprintf(b, n, "-"); break;
    case WARP_PITCH: snprintf(b, n, "%+d", (int)ps_semi); break;
    default: b[0] = 0;
    }
}

/* ---------- the tape ---------- */

/* del >= 2, a Hermite read. Whole samples and the fraction are split before
 * going to float: seconds back, a float alone is too coarse and adds grit. */
static inline float tape(const Delay *d, double del)
{
    if (del > (double)(WN - 8)) del = (double)(WN - 8);
    int i = (int)del;
    float f = (float)(del - (double)i);
    float x0 = delay_tap(d, i - 1), x1 = delay_tap(d, i), x2 = delay_tap(d, i + 1), x3 = delay_tap(d, i + 2);
    float c1 = 0.5f * (x2 - x0), c2 = x0 - 2.5f * x1 + 2.f * x2 - 0.5f * x3, c3 = 0.5f * (x3 - x0) + 1.5f * (x1 - x2);
    return ((c3 * f + c2) * f + c1) * f + x1;
}

static inline float tape_at(const Delay *d, unsigned pos) { return d->buf[pos & (unsigned)d->mask]; }   /* a fixed spot */

/* Every mode keeps taping, so there's always something to freeze. A sound held
 * frozen for long pauses it (with a tiny fade) before it would be recorded over. */
static inline void tape_write(float l, float r)
{
    int full = engaged && since > WN - (int)((SCRUB_S + 1.f) * sr);
    tape_g = clampf(tape_g + (full ? -1.f : 1.f) / (0.005f * sr), 0.f, 1.f);
    if (full && tape_g <= 0.f) return;
    delay_write(&tl, l * tape_g);
    delay_write(&tr, r * tape_g);
    if (engaged) since++;
}

/* STUTTER / SCRUB: freeze what was just played while the stick is pushed. 1: it has just been frozen */
static inline int freeze(int on)
{
    if (!on && act < 0.001f) engaged = 0;
    if (!on || engaged) return 0;
    engaged = 1;
    anchor = (unsigned)tl.w;
    since = 0;
    return 1;
}

/* ---------- the modes: dry in, the mode's sound out ---------- */

/* One filter each way, always both in the path, so crossing the middle never jumps. */
static inline void filter_tick(float *l, float *r)
{
    if (--fl_cnt <= 0) {
        fl_cnt = 32;
        float lo = 20000.f, hi = 20.f, res = (0.1f + 0.425f * (ys + 1.f)) * fminf(1.f, 5.f * fabsf(xs));
        if (xs < 0.f) fl_hz = lo = 20000.f * powf(150.f / 20000.f, -xs);
        else fl_hz = hi = 20.f * powf(6000.f / 20.f, xs);
        svf_set(&fl_l, lo, xs < 0.f ? res : 0.f, sr); svf_set(&fl_r, lo, xs < 0.f ? res : 0.f, sr);
        svf_set(&fh_l, hi, xs < 0.f ? 0.f : res, sr); svf_set(&fh_r, hi, xs < 0.f ? 0.f : res, sr);
    }
    float hl, hr;
    svf_tick(&fh_l, svf_tick(&fl_l, *l, 0, 0), 0, &hl);
    svf_tick(&fh_r, svf_tick(&fl_r, *r, 0, 0), 0, &hr);
    *l = soft_clip(hl); *r = soft_clip(hr);
}

static inline void stutter_tick(float *l, float *r, int on)
{
    if (freeze(on)) st_ph = 0;
    float len = st_len = 0.5f * powf(0.06f, 0.5f * (xs + 1.f)) * sr;   /* left: long repeats, right: tiny glitches */
    float down = ys < 0.f ? -ys : 0.f, chop = ys > 0.f ? ys : 0.f;
    st_ph += 1.0 - 0.5 * down;                                         /* down: each repeat drops in pitch */
    if (st_ph >= len) st_ph = fmod(st_ph, len);
    if (!engaged) return;
    float p = (float)st_ph, duty = (1.f - 0.7f * chop) * len;          /* up: choppier */
    float env = fminf(1.f, fminf(p, len - p) / fminf(0.004f * sr, len * 0.25f));
    if (p > duty) env *= fmaxf(0.f, 1.f - (p - duty) / (0.003f * sr));
    float back = len - p;                                              /* from the frozen sound's end */
    int whole = (int)ceilf(back);
    float f = (float)whole - back;
    unsigned k = anchor - (unsigned)whole;
    float a = tape_at(&tl, k), b = tape_at(&tr, k);
    if (whole > 1) { a += (tape_at(&tl, k + 1) - a) * f; b += (tape_at(&tr, k + 1) - b) * f; }
    *l = a * env; *r = b * env;
}

static inline void scrub_tick(float *l, float *r, int on)
{
    const float glen = 0.08f * sr;
    sc_back = 0.5f * (1.f - xs) * SCRUB_S * sr + 0.1f * sr;            /* left: further back */
    float spray = 0.5f * (ys + 1.f) * 0.15f * sr;
    if (freeze(on)) {
        gr_ph[0] = 0.f; gr_ph[1] = 0.5f;
        gr_pos[0] = gr_pos[1] = fmaxf(sc_back, glen + 16.f);
    }
    if (!engaged) return;
    float wl = 0.f, wr = 0.f;
    for (int g = 0; g < 2; g++) {
        gr_ph[g] += 1.f / glen;
        if (gr_ph[g] >= 1.f) { gr_ph[g] -= 1.f; gr_pos[g] = fmaxf(sc_back + rng_bi(&rng) * spray, glen + 16.f); }
        float w = 0.5f - 0.5f * cosf(gr_ph[g] * TAU);
        unsigned k = anchor - (unsigned)gr_pos[g] + (unsigned)(gr_ph[g] * glen);
        wl += tape_at(&tl, k) * w;
        wr += tape_at(&tr, k) * w;
    }
    *l = wl; *r = wr;
}

/* only the echoes: they ring on over the dry sound after the stick is let go */
static inline void dub_tick(float *l, float *r, int on)
{
    float tt = 0.06f * powf(0.75f / 0.06f, 0.5f * (xs + 1.f)) * sr;
    dub_t += (tt - dub_t) * 0.0004f;                                   /* slides, so moving it warbles like tape */
    dub_send = clampf(dub_send + (on ? 1.f : -1.f) / (0.005f * sr), 0.f, 1.f);   /* lets sound in only while pushed, without a click */
    float fb = 0.3f + 0.335f * (ys + 1.f);
    float el = delay_read(&dub_l, dub_t), er = delay_read(&dub_r, dub_t * 1.01f);
    dub_lp_l += (el - dub_lp_l) * 0.25f; dub_lp_r += (er - dub_lp_r) * 0.25f;
    delay_write(&dub_l, soft_clip(*l * dub_send + dub_lp_r * fb));     /* crossed: the repeats swap sides */
    delay_write(&dub_r, soft_clip(*r * dub_send + dub_lp_l * fb));
    dub_lv = fmaxf(fmaxf(fabsf(el), fabsf(er)), dub_lv * 0.99998f);    /* held long enough to bridge the repeats */
    *l = el; *r = er;
}

static inline void pitch_mode_tick(float *l, float *r)
{
    float dl = *l, dr = *r, want = xs * 12.f;
    if (fabsf(want - ps_semi) > 0.6f) ps_semi = rintf(want);           /* a little grip, so it doesn't flicker between two notes */
    if (act < 0.0005f) {                                               /* resting: just keep it fed */
        delay_write(&ps_l.d, dl); delay_write(&ps_r.d, dr);
        delay_write(&ps_hl.d, dl); delay_write(&ps_hr.d, dr);
        return;
    }
    float ratio = powf(2.f, ps_semi / 12.f), sh = ys > 0.f ? ys * 0.6f : 0.f, dry = ys < 0.f ? -ys * 0.5f : 0.f;
    float pl = pitch_tick(&ps_l, dl, ratio), pr = pitch_tick(&ps_r, dr, ratio);
    float hl = pitch_tick(&ps_hl, pl, 2.f), hr = pitch_tick(&ps_hr, pr, 2.f);
    *l = pl * (1.f - dry) + dl * dry + hl * sh;                        /* up: an octave above; down: the dry sound back in */
    *r = pr * (1.f - dry) + dr * dry + hr * sh;
}

static void wash_clear(void)
{
    for (int k = 0; k < NAP; k++) { delay_clear(&apl[k].d); delay_clear(&apr[k].d); }
    delay_clear(&fbl); delay_clear(&fbr);
    damp_l = damp_r = 0.f;
    wash_dirty = 0;
}

static inline void tape_tick(float *l, float *r)
{
    const double jump_up = 0.10 * sr;            /* speeding up: how far back the head hops */
    const double jump_dn = 0.50 * sr;            /* very slow for very long: hop forward this much */
    const double lag_max = (double)WN - 0.6 * sr;
    const double catch_k = 1.0 / (0.30 * sr);    /* letting go: catch up over a few tenths of a second */
    const double fsamp = 0.015 * sr;             /* the crossfade, in samples */
    const double snap = 0.12 * sr;               /* further behind than this when let go: snap back instead */
    float up = ys > 0.f ? ys : 0.f;
    ysw += (up - ysw) * (up > ysw ? ky : kwash_down);

    /* the tape's speed */
    int still = fabsf(xs) < 0.02f;
    double s;
    if (still) {
        if (lag > snap && fade >= 1.f) {         /* let go after a long stretch: back to the present with a soft crossfade */
            lag_old = lag; lag = 0.0; fade = 0.f; fade_rate = fade_step * 0.3f;
        }
        s = lag > 0.5 ? 1.0 + fmin(lag * catch_k, 0.3) : 1.0;   /* let go: a short catch-up */
        if (lag <= 0.5 && fade >= 1.f) lag = 0.0;
    } else s = xs < 0.f ? 1.0 + 0.75 * xs : 1.0 + xs;           /* 0.25x .. 2x */

    lag += 1.0 - s;
    if (fade < 1.f) lag_old = fmax(lag_old + 1.0 - s, 0.0);
    if (fade >= 1.f) {
        if (s > 1.0 && !still && lag < 4.0 + fsamp * (s - 1.0)) {   /* about to overtake the present: hop back */
            lag_old = lag; lag += jump_up; fade = 0.f; fade_rate = fade_step;
        } else if (lag > lag_max) {                                 /* fallen too far behind: hop forward */
            lag_old = lag; lag -= jump_dn; fade = 0.f; fade_rate = fade_step;
        }
    }
    if (lag < 0.0) lag = 0.0;
    spd = (float)s;

    float a = tape(&tl, 2.0 + lag), b = tape(&tr, 2.0 + lag);
    if (fade < 1.f) {
        float g_new = 0.5f - 0.5f * cosf(fade * PI_F), g_old = 1.f - g_new;   /* sums to 1: no bump in level */
        a = a * g_new + tape(&tl, 2.0 + lag_old) * g_old;
        b = b * g_new + tape(&tr, 2.0 + lag_old) * g_old;
        fade = fminf(1.f, fade + fade_rate);
    }

    /* the wash (cleared once it has gone, so an old tail never comes back) */
    if (ysw > 0.0005f) {
        wash_dirty = 1;
        float fbg = 0.42f + 0.38f * ysw;
        damp_l += (delay_tap(&fbl, fb_len_l) - damp_l) * damp_k;
        damp_r += (delay_tap(&fbr, fb_len_r) - damp_r) * damp_k;
        float wl = a + damp_r * fbg, wr = b + damp_l * fbg;   /* crossed feedback: wider */
        for (int k = 0; k < NAP; k++) { wl = allpass_tick(&apl[k], wl, 0.65f); wr = allpass_tick(&apr[k], wr, 0.65f); }
        delay_write(&fbl, wl);
        delay_write(&fbr, wr);
        a = a * (1.f - 0.55f * ysw) + soft_clip(wl * 0.9f) * ysw;
        b = b * (1.f - 0.55f * ysw) + soft_clip(wr * 0.9f) * ysw;
    } else if (wash_dirty) wash_clear();

    /* the dark filter */
    float d = ys < 0.f ? -ys : 0.f;
    dark_mix += ((d > 0.002f ? 1.f : 0.f) - dark_mix) * ky;
    if (dark_mix > 0.0005f) {
        if (--dark_cnt <= 0) {
            dark_cnt = 32;
            float fc = 18000.f * powf(250.f / 18000.f, d), res = 0.15f + 0.35f * d;
            svf_set(&lp_l, fc, res, sr);
            svf_set(&lp_r, fc, res, sr);
        }
        a += (svf_tick(&lp_l, a, 0, 0) - a) * dark_mix;
        b += (svf_tick(&lp_r, b, 0, 0) - b) * dark_mix;
    } else {
        lp_l.ic1 = lp_l.ic2 = lp_r.ic1 = lp_r.ic2 = 0.f;
        dark_cnt = 0;
    }
    *l = a; *r = b;
}

/* the old mode's sound has faded out: start the new one with nothing left over */
static void mode_start(int m)
{
    mode = m;
    mode_next = -1;
    engaged = 0;
    act = 0.f;
    lag = 0.0; fade = 1.f; spd = 1.f;
    ysw = dark_mix = 0.f;
    wash_clear();
    if (m == WARP_FILTER) { fl_l.ic1 = fl_l.ic2 = fl_r.ic1 = fl_r.ic2 = fh_l.ic1 = fh_l.ic2 = fh_r.ic1 = fh_r.ic2 = 0.f; fl_cnt = 0; }
    if (m == WARP_DUB) { delay_clear(&dub_l); delay_clear(&dub_r); dub_lp_l = dub_lp_r = dub_send = dub_lv = 0.f; }
}

void warp_process(float *l, float *r, int n)
{
    if (!ready) return;
    const float mstep = 1.f / (0.03f * sr);
    if (mode_req != mode && mode_next < 0) mode_next = mode_req;
    for (int i = 0; i < n; i++) {
        if (mode_next >= 0) {                    /* switching: dip out, switch, come back */
            mode_fade -= mstep;
            if (mode_fade <= 0.f) { mode_fade = 0.f; mode_start(mode_next); }
        } else if (mode_fade < 1.f) mode_fade = fminf(1.f, mode_fade + mstep);

        xs += (tx - xs) * kx;
        ys += (ty - ys) * ky;
        float dl = l[i], dr = r[i], wl = dl, wr = dr;
        tape_write(dl, dr);
        int on = fabsf(xs) > 0.03f || fabsf(ys) > 0.03f;
        float m = mode_fade;
        if (mode != WARP_TAPE) { act += ((on ? 1.f : 0.f) - act) * ky; m *= act; }
        switch (mode) {
        case WARP_TAPE:    tape_tick(&wl, &wr); break;
        case WARP_FILTER:  filter_tick(&wl, &wr); break;
        case WARP_STUTTER: stutter_tick(&wl, &wr, on); break;
        case WARP_SCRUB:   scrub_tick(&wl, &wr, on); break;
        case WARP_PITCH:   pitch_mode_tick(&wl, &wr); break;
        case WARP_DUB:
            dub_tick(&wl, &wr, on);
            l[i] = dl + wl * 0.7f * mode_fade;
            r[i] = dr + wr * 0.7f * mode_fade;
            continue;
        }
        l[i] = dl + (wl - dl) * m;
        r[i] = dr + (wr - dr) * m;
    }
}
