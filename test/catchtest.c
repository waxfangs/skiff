/* CATCH's saving with effects, through the real chain and real presets.
 * catch.c is included whole so a take can be put in without a mic. */
#include "../catch.c"
#include "../engine.h"
#include "../patch.h"

void audio_lock(void) {}
void audio_unlock(void) {}
void audio_hold_input(int h) { (void)h; }
void audio_feed_open(int b) { (void)b; }
void audio_feed(const float *lr, int n) { (void)lr; (void)n; }
void audio_feed_close(void) {}
void nlog(const char *f, ...) { (void)f; }

static int fails;
static void check(const char *what, int ok) { printf("  %-58s %s\n", what, ok ? "yes" : "NO"); fails += !ok; }

static void fake_take(float seconds)
{
    raw_n = (int)(seconds * rate);
    before_n = 0;
    for (int i = 0; i < raw_n; i++) {
        float t = i / (float)rate;
        raw[2 * i] = raw[2 * i + 1] = 0.4f * sinf(6.2832f * 220.f * t) * expf(-fmodf(t, 0.5f) * 5.f);
    }
    take_base[0] = 0;
    keep_take();
    state = CATCH_TAKE;
}

/* the world, as the mic hears it: the same sample for the same moment, always */
static int world_at;
static float world_amp = 0.2f, world_hz = 331.f, world_dc;
static float world(int i) { return world_dc + world_amp * (0.8f * sinf(6.2831853f * fmodf(world_hz / rate * (float)(i % rate), 1.f)) + 0.2f * (float)((unsigned)i * 2654435761u >> 16 & 1023) / 1023.f); }
static void hear(float seconds, int block)
{
    static float lr[2048];
    for (int n = (int)(seconds * (float)rate); n > 0; n -= block) {
        int m = n < block ? n : block;
        for (int i = 0; i < m; i++) lr[2 * i] = lr[2 * i + 1] = world(world_at++);
        mic_in(lr, m);
    }
}

static float rms(const float *x, int a, int b) { double e = 0; for (int i = a; i < b; i++) e += x[i] * x[i]; return (float)sqrt(e / (b - a)); }

static int wav(const char *name, int *ch, float *sec, float *last);

/* outdoors: look-back, gain, low cut, what was too loud, and listening */
static void outdoors(void)
{
    static float l[512], r[512];
    char msg[160];
    mic = 1;
    state = CATCH_READY; take_n = 0; look_n = 0;
    hear(12.34f, 512);
    float lk[CATCH_LOOK_PEAKS];
    int n = catch_look(lk);
    check("ready: it holds the last 5 seconds", n >= CATCH_BACK_S * CATCH_PEAKS_PER_S - 1 && n <= CATCH_LOOK_PEAKS && lk[0] > 0.1f && lk[n - 1] > 0.1f);
    int pressed = world_at;
    catch_record();
    check("A: the clock starts at 0", catch_rec_seconds() == 0.f);
    hear(3.21f, 512);
    int bad = 0;
    for (int i = 0; i < raw_n; i++) if (raw[2 * i] != world(pressed - before_n + i)) bad++;
    check("no sample lost or repeated where they join", bad == 0 && raw_n == before_n + world_at - pressed && before_n >= CATCH_BACK_S * rate - rate / 50);
    int live_n = npeaks, off = 0;
    static float was[CATCH_MAX_PEAKS];
    memcpy(was, peaks, sizeof(was));
    catch_stop();
    for (int k = 0; k < live_n; k++) if (fabsf(was[k] - peaks[k]) > 0.02f) off++;
    check("the waveform while recording was the right one", off == 0 && live_n >= npeaks - 1);
    check("IN is where A was pressed", trim_a == before_n && trim_b == take_n && fabsf(catch_trim_seconds() - 3.21f) < 0.001f);
    catch_play_start();
    check("and that's where it plays from", (int)play_at == before_n);
    for (int k = 0; k < 200; k++) catch_trim_move(-1, k);
    check("IN slides back over what came before", trim_a == 0);
    catch_clear();
    check("cleared: the look-back starts again", catch_look(lk) == 0);

    hear(1.5f, 480);
    catch_record(); hear(0.2f, 480); catch_stop();
    check("A, A: just what came before, all of it", catch_state() == CATCH_TAKE && trim_a == 0 && fabsf(catch_take_seconds() - 1.7f) < 0.001f);
    catch_clear();
    catch_record(); hear(0.05f, 480); catch_stop();
    check("A, A with nothing held: no take", catch_state() == CATCH_READY);
    hear(8.f, 512);
    catch_record(); hear(70.f, 512); next_look = 1e9; catch_poll(0);
    check("60 seconds from A, and the look-back as well", catch_state() == CATCH_TAKE && fabsf(catch_trim_seconds() - 60.f) < 0.001f && catch_take_seconds() > 64.9f && catch_just_filled());
    while (catch_speed_step(-1)) {}
    trim_a = 0; take_id++;
    catch_save();
    int ch; float sec, last;
    check("all 65 of them save at quarter speed", catch_just_saved(msg, sizeof(msg)) == 1 && wav(msg, &ch, &sec, &last) && fabsf(sec - 4.f * catch_take_seconds()) < 0.1f);
    catch_clear();

    /* gain */
    while (catch_gain_step(-1)) {}
    world_amp = 0.02f; world_dc = 0.03f;
    float dry = 0, up = 0;
    for (int g = 0; g < 2; g++) {
        hear(1.f, 512); catch_record(); hear(2.f, 512); catch_stop();
        *(g ? &up : &dry) = rms(take, 0, take_n);
        catch_clear();
        catch_gain_step(1); catch_gain_step(1);
    }
    check("+12 dB is four times as loud, the mic's offset gone", fabsf(up / dry - 4.f) < 0.01f);
    world_amp = 0.5f; world_dc = 0;
    hear(1.f, 512); catch_record(); hear(2.f, 512); catch_stop();
    float top = 0;
    for (int i = 0; i < take_n; i++) top = fmaxf(top, fabsf(take[i]));
    check("too much gain stops short of distorting", top > 0.97f && top <= 0.981f && !catch_take_loud());
    catch_clear();
    while (catch_gain_step(-1)) {}

    /* low cut: thumps and wind go, birds stay, and an offset doesn't thump */
    static const float HZ[4] = { 25, 50, 120, 2000 };
    float db[CUTS][4];
    world_amp = 0.2f; world_dc = 0.1f;
    float start = 0;
    for (int c = 0; c < CUTS; c++, catch_cut_next())
        for (int k = 0; k < 4; k++) {
            state = CATCH_REC; before_n = 0; raw_n = 2 * rate;
            for (int i = 0; i < raw_n; i++) raw[2 * i] = raw[2 * i + 1] = 0.1f + 0.2f * sinf(6.2831853f * fmodf(HZ[k] / rate * (float)(i % rate), 1.f));
            storing = 0; catch_stop(); catch_stop_play();
            db[c][k] = 20.f * log10f(rms(take, rate / 2, 2 * rate) / 0.141421f);
            if (c) for (int i = 0; i < rate / 20; i++) start = fmaxf(start, fabsf(take[i]));
            catch_clear();
        }
    for (int c = 1; c < CUTS; c++) printf("    %s cut: 25 Hz %.0f, 50 Hz %.0f, 120 Hz %.1f, 2 kHz %.2f dB\n", c == 1 ? "rumble" : "wind", db[c][0], db[c][1], db[c][2], db[c][3]);
    check("off: nothing is cut", fabsf(db[0][0]) < 0.05f && fabsf(db[0][3]) < 0.05f);
    check("rumble: thumps go, the rest stays", db[1][0] < -35.f && db[1][1] < -15.f && db[1][2] > -0.5f && fabsf(db[1][3]) < 0.05f);
    check("wind: cuts higher", db[2][1] < -35.f && db[2][2] < -8.f && fabsf(db[2][3]) < 0.05f);
    check("it starts without a thump", start < 0.35f && catch_cut() == CUT_OFF);

    /* too loud */
    world_dc = 0; world_amp = 0.2f;
    hear(1.f, 512);
    check("a fair level isn't too loud", !catch_too_loud());
    catch_record(); hear(2.f, 512);
    float flat[128];
    for (int i = 0; i < 128; i++) flat[i] = 1.f;
    mic_in(flat, 64);
    check("a distorted moment: it says so", catch_too_loud());
    hear(1.f, 512);
    check("and still does a second later", catch_too_loud());
    hear(2.f, 512);
    check("then lets it go", !catch_too_loud());
    catch_stop();
    int marks = 0;
    for (int k = 0; k < npeaks; k++) marks += loud_at[k];
    check("the take remembers where", marks >= 1 && marks <= 2 && loud_at[3 * CATCH_PEAKS_PER_S] && catch_take_loud());
    trim_a = 4 * rate;
    check("trimmed off, the take is fine", !catch_take_loud());
    catch_clear();

    /* listening: what audio.c does, the mic already in l and r */
#define LIVE(secs) for (int q = 0; q < (int)((secs) * (float)rate / 512.f); q++)
#define WORLD for (int i = 0; i < 512; i++) l[i] = r[i] = world(world_at + i); hear(512.5f / (float)rate, 512)
    float pk = 0, step = 0, prev = 0;
    LIVE(0.5f) { WORLD; catch_fill(l, r, 512); for (int i = 0; i < 512; i++) pk = fmaxf(pk, fabsf(l[i])); }
    check("not listening: silent", pk == 0.f);
    catch_listen(1);
    LIVE(1.f) { WORLD; catch_fill(l, r, 512); for (int i = 0; i < 512; i++) pk = fmaxf(pk, fabsf(l[i])); }
    check("listening: the mic", pk > 0.15f && pk < 0.25f);
    catch_record();
    int at = world_at;
    float worst = 0;
    static float heard[48000];
    for (int k = 0; k < 60; k++) { WORLD; catch_fill(l, r, 512); memcpy(heard + 512 * k, l, sizeof(l)); }
    for (int i = 0; i < 512 * 60; i++) worst = fmaxf(worst, fabsf(heard[i] - (world(at + i) - 0.1f * world_amp)));
    check("still, while it records, and it sounds the same", catch_state() == CATCH_REC && worst < 0.02f);
    hear(1.f, 512);
    catch_stop(); catch_stop_play();
    LIVE(0.2f) { WORLD; catch_fill(l, r, 512); }
    for (int i = 0, z = 1; i < 512; i++) { z = z && l[i] == 0.f; if (i == 511) check("a take: the mic goes quiet", z); }
    catch_clear();
    world_amp = 0.1f; world_hz = 110.f;
    unsigned dice = 5;
    float base = 0;
    for (int i = 1; i < 4000; i++) base = fmaxf(base, fabsf(world(i) - world(i - 1)));
    LIVE(40.f) {
        if (q % 13 == 0) { dice = dice * 1103515245u + 12345u; int d = dice >> 16 & 3; if (d == 0) catch_cut_next(); else if (d == 1) catch_listen(!catch_listening()); else catch_gain_step(d == 2 && catch_gain_db() < 12 ? 1 : -1); }
        WORLD; catch_fill(l, r, 512);
        for (int i = 0; i < 512; i++) { step = fmaxf(step, fabsf(l[i] - prev)); prev = l[i]; }
    }
    check("switching gain, cut and listening about: no clicks", step < base * 4.f * 1.15f);
    while (catch_gain_step(-1)) {}
    while (catch_cut() != CUT_OFF) catch_cut_next();
    catch_listen(1);
    world_amp = 1.f;
    pk = 0;
    LIVE(1.5f) { WORLD; catch_fill(l, r, 512); for (int i = 0; i < 512; i++) pk = fmaxf(pk, fabsf(l[i])); }
    check("a loud second and a half is let through, rounded off", catch_listening() && pk > 0.8f && pk < 1.f);
    LIVE(1.f) { WORLD; catch_fill(l, r, 512); }
    for (int i = 0, z = 1; i < 512; i++) { z = z && l[i] == 0.f; if (i == 511) check("a howl stops by itself, and says so once", z && !catch_listening() && catch_howled() && !catch_howled()); }
    world_amp = 0.2f; world_hz = 331.f;
    static float side[1024];
    mic_e[0] = mic_e[1] = 0;           /* as when it's plugged in */
    for (int q = 0; q < 200; q++) { for (int i = 0; i < 512; i++) { side[2 * i] = world(i); side[2 * i + 1] = 0.f; } mic_in(side, 512); }
    check("a mic on one side only is heard in both ears", mic_side == 0);
    mic_side = -1;
    look_n = 0;
    mic = 0;
}

/* what audio.c and main.c do; returns how many seconds it ran */
static float print(const char *tag, float out_peak[1], int cancel_at)
{
    static float l[512], r[512];
    int n = 0;
    out_peak[0] = 0;
    catch_set_through(1);
    if (catch_print_start(tag) != 1) return -1;
    while (catch_print_state() != PRINT_DONE && n < 200 * rate) {
        catch_fill(l, r, 512);
        engine_process(l, r, 512);
        catch_print_feed(l, r, 512);
        for (int i = 0; i < 512; i++) if (fabsf(l[i]) > out_peak[0]) out_peak[0] = fabsf(l[i]);
        n += 512;
        if (cancel_at && n > cancel_at) { catch_print_cancel(); return 0; }
    }
    catch_print_save();
    return n / (float)rate;
}

static int wav(const char *name, int *ch, float *sec, float *last)
{
    char path[400];
    unsigned char h[44], e[6];
    snprintf(path, sizeof(path), "%s/%s", save_dir, name);
    FILE *f = fopen(path, "rb");
    if (!f || fread(h, 1, 44, f) != 44) { if (f) fclose(f); return 0; }
    unsigned data = h[40] | h[41] << 8 | h[42] << 16 | (unsigned)h[43] << 24;
    *ch = h[22];
    *sec = data / (3.f * *ch) / (h[24] | h[25] << 8 | h[26] << 16);
    fseek(f, 0, SEEK_END);
    int ok = ftell(f) == 44 + (long)data && h[32] == *ch * 3;
    fseek(f, -600, SEEK_END);
    *last = 0;
    if (fread(e, 1, 6, f) == 6) *last = fabsf((float)((int)((unsigned)e[0] << 8 | (unsigned)e[1] << 16 | (unsigned)e[2] << 24) >> 8) / 8388608.f);
    fclose(f);
    return ok;
}

static void load(int p)
{
    engine_load(patch_get(p)->slot);
    engine_set_patch_level(patch_get(p)->level_db);
}

int main(void)
{
    char dir[] = "/tmp/skiff-catch-XXXXXX", msg[160], cmd[200];
    if (!mkdtemp(dir)) return 1;
    setenv("SKIFF_CATCH_DIR", dir, 1);
    printf("catch:\n");
    engine_init(48000.f);
    patch_init("/tmp/skiff-no-such-patches.txt");
    catch_open(48000.f);
    float pk, sec, last;
    int ch;

    /* an empty rack: same length, same sound, both sides */
    SlotSpec none[NSLOTS];
    memset(none, 0, sizeof(none));
    engine_load(none);
    fake_take(2.f);
    trim_a = rate / 2; trim_b = rate * 3 / 2;
    print("rack", &pk, 0);
    check("rack saved", catch_just_saved(msg, sizeof(msg)) == 1 && strstr(msg, "_01_rack.wav"));
    check("stereo, the length of the trim", wav(msg, &ch, &sec, &last) && ch == 2 && sec > 0.99f && sec < 1.3f);
    float worst = 0;
    for (int i = rate / 10; i < rate * 9 / 10; i++) {
        float best = 9;                /* the block the take starts on is exact; DC filtering moves it a hair */
        for (int s = -2; s <= 2; s++) best = fminf(best, fabsf(raw[2 * (i + s)] - take[trim_a + i]));
        worst = fmaxf(worst, best);
    }
    check("starts exactly at IN, nothing lost", worst < 0.03f);
    check("marked as saved, for these effects only", catch_print_saved("rack") && !catch_print_saved("fx07") && !catch_take_saved());
    print("fx07", &pk, 0);
    catch_just_saved(msg, sizeof(msg));
    check("saved again through others, it remembers them all", catch_print_saved("rack") && catch_print_saved("fx07") && !catch_print_saved("fx08"));

    /* the dry take gets the same number; again: a new name */
    catch_save();
    check("dry take shares its number", catch_just_saved(msg, sizeof(msg)) == 1 && strstr(msg, "_01.wav"));
    print("rack", &pk, 0);
    check("the same again doesn't overwrite", catch_just_saved(msg, sizeof(msg)) == 1 && strstr(msg, "_01_rack_2.wav"));
    print("rack", &pk, rate / 2);
    check("cancelled: nothing saved", catch_just_saved(msg, sizeof(msg)) == 0 && catch_print_state() == PRINT_IDLE);
    trim_a = 0; take_id++;
    check("moved a marker: not saved any more", !catch_print_saved("rack") && !catch_print_saved("fx07") && !catch_take_saved());
    catch_save();
    check("trimmed again, the dry take gets a new number", catch_just_saved(msg, sizeof(msg)) == 1 && strstr(msg, "_02.wav"));
    fake_take(1.f);
    print("rack", &pk, 0);
    check("a new take, a new number", catch_just_saved(msg, sizeof(msg)) == 1 && strstr(msg, "_03_rack.wav"));
    for (int i = 0; i < take_n; i++) take[i] = 0;
    print("rack", &pk, 0);
    check("silence isn't saved", catch_just_saved(msg, sizeof(msg)) == -1);

    /* clearing a take: nothing is left, nothing records, and the next one is new */
    static float cl[512], cr[512];
    int had = take_id;
    fake_take(1.f);
    catch_save();
    catch_just_saved(msg, sizeof(msg));
    check("a take that's saved and playing", catch_take_saved() && (catch_play_start(), catch_playing()));
    mic = 1;                           /* as if the adapter were in */
    catch_clear();
    check("cleared: READY, not recording", catch_state() == CATCH_READY && !storing);
    int np;
    catch_peaks(&np);
    check("no take, no waveform, not playing", catch_take_seconds() == 0.f && np == 0 && !catch_playing() && !catch_take_saved());
    float loud = 0;
    cl[0] = cr[0] = 1;
    catch_fill(cl, cr, 512);
    for (int i = 0; i < 512; i++) loud = fmaxf(loud, fmaxf(fabsf(cl[i]), fabsf(cr[i])));
    check("silent", loud == 0.f);
    check("nothing to save or play", catch_save() == 0 && catch_print_start("rack") == 0 && (catch_play_toggle(), !catch_playing()));
    catch_record();
    check("then A records", catch_state() == CATCH_REC && storing);
    catch_clear();
    check("clearing does nothing while recording", catch_state() == CATCH_REC && storing);
    storing = 0;
    fake_take(1.f);
    check("the next take isn't saved yet, and starts untrimmed", take_id > had + 1 && !catch_take_saved() && !catch_trimmed());
    mic = 0;
    catch_clear();
    check("cleared without the adapter: NO MIC YET", catch_state() == CATCH_NOMIC && catch_take_seconds() == 0.f);
    catch_record();
    check("and A can't record", catch_state() == CATCH_NOMIC && !storing);

    /* tape speed: pitch, length, direction, names, and what counts as saved */
    load(0);
    engine_load(none);
    fake_take(2.f);
    for (int i = 0; i < take_n; i++) take[i] = 0.4f * sinf(6.2831853f * 440.f * i / (float)rate);   /* steady, to measure */
    check("a new take is at normal speed, forwards", catch_speed() == CATCH_NORMAL && !catch_backwards());
    static const char *NAMES[CATCH_SPEEDS] = { "_quarter.wav", "_third.wav", "_half.wav", "_twothirds.wav", "_threequarter.wav", ".wav", "_fast.wav", "_double.wav" };
    while (catch_speed_step(-1)) {}
    int good = 1;
    for (int k = 0; k < CATCH_SPEEDS; k++) {
        good = good && catch_speed() == k && !catch_take_saved() && catch_save() == 1 && catch_just_saved(msg, sizeof(msg)) == 1;
        good = good && strstr(msg, NAMES[k]) && catch_take_saved() && catch_save() == 2;
        good = good && wav(msg, &ch, &sec, &last) && ch == 1 && fabsf(sec - 2.f / catch_speed_ratio()) < 0.01f;
        if (k != CATCH_NORMAL) {       /* what it should be: the same sine, at the new pitch */
            float off = 0, hz = 440.f * catch_speed_ratio();
            for (int i = rate / 10; i < rate; i++) off = fmaxf(off, fabsf(raw[i] - 0.4f * sinf(6.2831853f * fmodf(hz * i / (float)rate, 1.f))));
            if (off > 0.002f) { printf("    %s is off by %.4f\n", catch_speed_label(), off); good = 0; }
        }
        if (!good) { printf("    stopped at %s: %s\n", catch_speed_label(), msg); break; }
        catch_speed_step(1);
    }
    check("every speed saves at its pitch, length and name", good);
    check("one recording, one number", strstr(msg, "_double.wav") && catch_take_kept());
    catch_flip_direction();
    check("backwards is another version, the take is still kept", !catch_take_saved() && catch_take_kept());
    while (catch_speed() != CATCH_NORMAL) catch_speed_step(-1);
    catch_save();
    check("backwards, named _rev", catch_just_saved(msg, sizeof(msg)) == 1 && strstr(msg, "_rev.wav") && raw[0] == take[take_n - 1] && raw[take_n - 1] == take[0]);
    /* what plays is what's saved */
    catch_speed_step(-1); catch_speed_step(-1); catch_speed_step(-1);
    catch_play_start();
    float differ = 0;
    static float played[6 * 48000];
    int got = 0;
    while (catch_playing() && got + 512 <= 6 * 48000) { catch_fill(cl, cr, 512); memcpy(played + got, cl, sizeof(cl)); got += 512; }
    check("backwards at half speed, it ends by itself", !catch_playing() && got > 4 * rate && got < 4 * rate + 1100);
    render(raw, raw_frames, trim_a, trim_b, catch_speed(), catch_backwards());
    for (int i = FADE; i < 4 * rate - 2 * FADE; i++) differ = fmaxf(differ, fabsf(played[i] - raw[i]));
    check("it plays just what's saved", differ < 0.002f);
    print("rack", &pk, 0);
    check("with effects: speed, then effects, in the name", catch_just_saved(msg, sizeof(msg)) == 1 && strstr(msg, "_half_rev_rack.wav") && wav(msg, &ch, &sec, &last) && sec > 3.99f && sec < 4.3f);
    check("saved at this speed only", catch_print_saved("rack") && (catch_speed_step(-1), !catch_print_saved("rack")));
    /* playing with it while it plays never clicks, and turning round at an edge doesn't stop it */
    catch_play_start();
    float was = 0, step = 0;
    unsigned dice = 7;
    for (int b = 0; b < 4000; b++) {
        if (b % 9 == 0) { dice = dice * 1103515245u + 12345u; if (dice >> 16 & 1) catch_speed_step(dice >> 17 & 1 ? 1 : -1); else catch_flip_direction(); }
        if (!catch_playing()) { was = 0; catch_play_start(); }
        catch_fill(cl, cr, 512);
        for (int i = 0; i < 512; i++) { step = fmaxf(step, fabsf(cl[i] - was)); was = cl[i]; }
    }
    check("changing speed and direction while it plays: no clicks", step < 0.06f);   /* the sine itself steps 0.046 at 2X */
    catch_stop_play();
    fake_take(1.f);
    check("the next take starts normal again", catch_speed() == CATCH_NORMAL && !catch_backwards() && !catch_take_kept());

    outdoors();

    /* every preset: it ends, isn't silent, doesn't clip, and finishes quietly */
    int bad = 0, capped = 0, done = 0;
    float longest = 0;
    fake_take(2.f);
    for (int p = 0; p < NPATCHES; p++) {
        if (!patch_get(p)->used) continue;
        char tag[16];
        snprintf(tag, sizeof(tag), "fx%02d", p + 1);
        load(p);
        float ran = print(tag, &pk, 0);
        int ok = catch_just_saved(msg, sizeof(msg)) == 1 && wav(msg, &ch, &sec, &last);
        ok = ok && ch == 2 && sec >= 2.f && sec < 17.1f && pk > 0.01f && pk <= 1.f && last < 0.003f;
        if (!ok) { printf("    %s %s: %.1f s, peak %.2f, end %.4f\n", tag, patch_get(p)->name, sec, pk, last); bad++; }
        if (sec > 16.9f) capped++;
        if (ran > longest) longest = ran;
        done++;
    }
    printf("  %d presets: %d wrong, %d reach the 15 s limit, longest save %.1f s\n", done, bad, capped, longest);
    fails += bad;

    /* the longest take with the longest tail fits */
    fake_take(60.f);
    load(0);
    float ran = print("fx01", &pk, 0);
    check("a full 60 s take saves", catch_just_saved(msg, sizeof(msg)) == 1 && wav(msg, &ch, &sec, &last) && sec >= 60.f && sec <= 75.1f && ran < 77.f);
    while (catch_speed_step(-1)) {}
    catch_save();
    check("a full take at quarter speed: four minutes", catch_just_saved(msg, sizeof(msg)) == 1 && wav(msg, &ch, &sec, &last) && fabsf(sec - 240.f) < 0.1f);

    catch_close();
    engine_shutdown();
    snprintf(cmd, sizeof(cmd), "rm -rf %s", dir);
    if (system(cmd)) {}
    printf(fails ? "%d FAILURES\n" : "all good\n", fails);
    return fails != 0;
}
