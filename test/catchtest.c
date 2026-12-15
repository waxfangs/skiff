/* CATCH's saving with effects, through the real chain and real presets.
 * catch.c is included whole so a take can be put in without a mic. */
#include "../catch.c"
#include "../engine.h"
#include "../patch.h"

void audio_lock(void) {}
void audio_unlock(void) {}
void audio_hold_input(int h) { (void)h; }
void nlog(const char *f, ...) { (void)f; }

static int fails;
static void check(const char *what, int ok) { printf("  %-58s %s\n", what, ok ? "yes" : "NO"); fails += !ok; }

static void fake_take(float seconds)
{
    raw_n = (int)(seconds * rate);
    for (int i = 0; i < raw_n; i++) {
        float t = i / (float)rate;
        raw[2 * i] = raw[2 * i + 1] = 0.4f * sinf(6.2832f * 220.f * t) * expf(-fmodf(t, 0.5f) * 5.f);
    }
    take_base[0] = 0;
    keep_take();
    state = CATCH_TAKE;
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
