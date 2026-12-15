/* WARP: the things that have gone wrong before, or easily could. */
#include "../warp.c"

static int fails;
static void check(const char *what, int ok) { printf("  %-62s %s\n", what, ok ? "yes" : "NO"); fails += !ok; }

static float L[512], R[512], last_out, peak, step;
static double t;

/* run a while with a tone (or silence) coming in and the stick at x, y */
static void run(float seconds, float hz, float x, float y)
{
    peak = step = 0;
    warp_set(x, y);
    for (int b = 0; b < (int)(seconds * sr / 512.f); b++) {
        for (int i = 0; i < 512; i++) { L[i] = R[i] = hz > 0 ? 0.4f * (float)sin(fmod(t * hz, 1.0) * 6.283185307) : 0.f; t += 1.0 / sr; }
        warp_process(L, R, 512);
        for (int i = 0; i < 512; i++) { peak = fmaxf(peak, fabsf(L[i])); step = fmaxf(step, fabsf(L[i] - last_out)); last_out = L[i]; }
    }
}
static void to(int m) { warp_set_mode(m); run(0.5f, 0, 0, 0); }

int main(void)
{
    char what[80];
    printf("warp:\n");
    warp_init(48000.f);
    for (int m = 0; m < WARP_MODES; m++) {
        to(m);
        run(2, 220, 0, 0);
        float worst = 0;
        for (int b = 0; b < 50; b++) {
            float dry[512];
            for (int i = 0; i < 512; i++) { dry[i] = L[i] = R[i] = 0.4f * (float)sin(fmod(t * 220, 1.0) * 6.283185307); t += 1.0 / sr; }
            warp_process(L, R, 512);
            for (int i = 2; i < 512; i++) worst = fmaxf(worst, fminf(fabsf(L[i] - dry[i]), fabsf(L[i] - dry[i - 1])));
        }
        snprintf(what, sizeof(what), "%s: centred, it's clean", warp_mode_name(m));
        check(what, worst < 0.0005f);
        /* thrown about: nothing blows up */
        float top = 0;
        unsigned dice = 99;
        for (int k = 0; k < 400; k++) {
            dice = dice * 1103515245u + 12345u;
            run(0.05f, 220, (float)(dice >> 16 & 255) / 127.5f - 1.f, (float)(dice >> 24) / 127.5f - 1.f);
            top = fmaxf(top, isfinite(peak) ? peak : 99.f);
        }
        run(40, 0, 0, 0);
        snprintf(what, sizeof(what), "%s: thrown about, stays in range (%.2f), then goes quiet", warp_mode_name(m), top);
        check(what, top < 1.6f && peak < 0.6f && (run(1, 0, 0, 0), peak < 0.001f) && !warp_busy());
    }
    for (int m = WARP_STUTTER; m <= WARP_SCRUB; m += WARP_SCRUB - WARP_STUTTER) {
        to(m);
        run(4, 220, 0, 0);
        run(0.5f, 220, 0.3f, 0);
        run(60, 0, 0.3f, 0);
        run(1, 0, 0.3f, 0);
        snprintf(what, sizeof(what), "%s: a frozen sound lasts as long as it's held", warp_mode_name(m));
        check(what, peak > 0.35f);
        run(3, 0, 0, 0);
        run(4, 330, 0, 0);
        run(1, 330, 0.3f, 0);
        check("  and afterwards it freezes the new sound", peak > 0.35f && engaged && since < 2 * 48000);
    }
    to(WARP_FILTER);
    run(1, 220, -0.3f, 0.5f);
    run(1, 220, 0.3f, 0.5f);
    check("FILTER: crossing the middle doesn't click", step < 0.02f);
    to(WARP_DUB);
    run(1, 220, 0, 1);
    to(WARP_FILTER);
    to(WARP_DUB);
    run(1, 0, 0, 0);
    check("DUB: old echoes don't come back with the mode", peak == 0.f);
    to(WARP_TAPE);
    run(1, 220, 0, 1);
    to(WARP_FILTER);
    run(2, 0, 0, 0);
    check("TAPE: its wash doesn't linger in another mode", !warp_busy());
    to(WARP_TAPE);
    run(1, 0, 0, 0);
    check("  or come back", peak < 0.001f);
    printf(fails ? "%d FAILURES\n" : "all good\n", fails);
    return fails != 0;
}
