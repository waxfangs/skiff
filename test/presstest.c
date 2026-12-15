/* What the buttons do: main.c is included whole and its real press() and
 * release() are called, with a pretend adapter mic. Mostly: nothing of yours is
 * ever replaced or lost without being asked first. */
#define main skiff_main
#include "../main.c"
#undef main
#include <sys/stat.h>

double stub_clock = 100;
void (*stub_mic)(void *, Uint8 *, int);

/* the parts of SKIFF that need the real machine */
void audio_lock(void) {}
void audio_unlock(void) {}
void audio_hold_input(int h) { (void)h; }
void audio_feed_open(int b) { (void)b; }
void audio_feed(const float *lr, int n) { (void)lr; (void)n; }
void audio_feed_close(void) {}
void audio_start(const AudioConfig *c) { (void)c; }
void audio_stop(void) {}
void audio_poll(double t) { (void)t; }
void audio_device_event(int a, int c, unsigned i) { (void)a; (void)c; (void)i; }
void audio_status(AudioStatus *s) { memset(s, 0, sizeof(*s)); s->out_ok = 1; snprintf(s->out_label, sizeof(s->out_label), "ADAPTER"); }
void audio_set_volume(float g) { (void)g; }
int  audio_outputs(OutChoice *o, int m) { (void)o; (void)m; return 0; }
int  audio_output_current(const OutChoice *l, int n) { (void)l; (void)n; return -1; }
void audio_choose_output(const char *k) { (void)k; }
const char *audio_output_pref(void) { return "auto"; }
void nlog_open(const char *p) { (void)p; }
void nlog(const char *f, ...) { (void)f; }
void nlog_close(void) {}
void volkeys_open(void) {}
void volkeys_close(void) {}
int  volkeys_found(void) { return 1; }
int  volkeys_poll(double t) { (void)t; return 0; }
void volmon_start(void) {}
void volmon_stop(void) {}
int  volmon_changed(int *p, int *m) { (void)p; (void)m; return 0; }
void line_mix_full(const char *c) { (void)c; }
void line_mix_restore(void) {}
void battery_read(int *p, int *c) { *p = 50; *c = 0; }
int  platform_is_pi(void) { return 0; }
float platform_temp_c(void) { return -1; }
void platform_health(int *a, int *b) { *a = *b = 0; }
int  mictest_run(uint32_t *fb, void (*p)(void), volatile int *r) { (void)fb; (void)p; (void)r; return 0; }

static int fails;
static void check(const char *what, int ok) { printf("  %-62s %s\n", what, ok ? "yes" : "NO"); fails += !ok; }

static void tap_b(int b) { press(b); stub_clock += 0.05; release(b); stub_clock += 0.3; }
static void sel(int b) { press(B_SELECT); stub_clock += 0.05; tap_b(b); release(B_SELECT); stub_clock += 0.1; }
static void wait_s(double s) { stub_clock += s; }
static int saying(const char *part) { return toast_t > 0 && strstr(toast, part) != NULL; }
static int named(int slot, const char *nm) { return patch_get(slot - 1)->used && !strcmp(patch_get(slot - 1)->name, nm); }
static void go(int slot) { mode = M_CHAIN; load_patch(slot - 1); stub_clock += 5; }

static void hear(float seconds)
{
    static float f[512 * 2];
    for (int n = (int)(seconds * 48000) / 512; n > 0 && stub_mic; n--) {
        for (int i = 0; i < 512; i++) f[2 * i] = f[2 * i + 1] = 0.3f * sinf((float)i * 0.0736f);
        stub_mic(NULL, (Uint8 *)f, (int)sizeof(f));
    }
}

static void patches_test(void)
{
    char was[PATCH_NAME], mine[PATCH_NAME];
    puts("SAVING PATCHES");
    /* the bug: a surprise, Select + X, Y replaced the patch you'd been on, without a word */
    go(7);
    snprintf(was, sizeof(was), "%s", patch_get(6)->name);
    surprise();
    snprintf(mine, sizeof(mine), "%s", scratch_name);
    sel(B_X);
    check("a surprise: MEMORY opens on the first empty slot", mode == M_PATCHES && patch_sel == 50);
    tap_b(B_Y);
    check("Y goes straight to naming: nothing there to replace", mode == M_NAME && !strstr(name_title, "REPLACES"));
    tap_b(B_START);
    check("it's saved there, and 07 is untouched", named(51, mine) && named(7, was) && patch_is_original(6) && !scratch && cur_patch == 50);

    sel(B_X);
    patch_sel = 6;
    tap_b(B_X);
    check("X in MEMORY: a surprise, and on to an empty slot", scratch && patch_sel == 51);
    patch_sel = 79;
    tap_b(B_X);
    check("already on an empty slot: it stays", patch_sel == 79);

    patch_sel = 6;
    tap_b(B_Y);
    check("Y on a slot with a patch asks, by name", mode == M_PATCHES && saying("Y AGAIN REPLACES 07") && saying(was));
    tap_b(B_DOWN); tap_b(B_Y);
    check("Y on another one asks again", mode == M_PATCHES && saying("REPLACES 08"));
    wait_s(5); tap_b(B_Y);
    check("too long since: it asks again", mode == M_PATCHES);
    tap_b(B_Y);
    check("Y twice: naming, and it says what goes", mode == M_NAME && strstr(name_title, "REPLACES"));
    tap_b(B_Y);
    check("cancelled: 08 is as it was", mode == M_PATCHES && patch_is_original(7));

    go(9);
    surprise();
    sel(B_A);
    check("Select + A with a surprise asks, by name", saying("AGAIN REPLACES 09") && patch_is_original(8));

    puts("BRINGING A PRESET BACK");
    go(7);
    surprise();
    snprintf(mine, sizeof(mine), "%s", scratch_name);
    sel(B_A); sel(B_A);
    check("07 replaced on purpose", named(7, mine) && !patch_is_original(6));
    SlotSpec kept[NSLOTS];
    memcpy(kept, patch_get(6)->slot, sizeof(kept));
    sel(B_X);
    int im = input_mode;
    sel(B_B);
    check("Select + B: the preset is back", patch_is_original(6) && named(7, was) && saying("IS BACK. YOURS IS NOW 52"));
    check("yours moved, whole, and you're still on it", named(52, mine) && patch_same(patch_get(51), kept) && cur_patch == 51);
    check("and the input is left alone", input_mode == im);
    sel(B_B);
    check("again: already the original, nothing moves", saying("ALREADY") && !patch_get(52)->used);
    patch_sel = 50; sel(B_B);
    check("51-100: no preset to bring back", saying("ARE YOURS") && patch_get(50)->used);
    patch_init("patches.txt");
    int same = 0;
    for (int i = 0; i < NPRESETS; i++) same += patch_is_original(i);
    check("read back from the card, all 50 are the originals", same == NPRESETS && named(52, mine));

    SlotSpec any[NSLOTS];
    memcpy(any, patch_get(0)->slot, sizeof(any));
    for (int i = 50; i < NPATCHES; i++) if (!patch_get(i)->used) patch_store(i, any, "FULL", 0);
    patch_store(6, kept, "MINE", 0);
    go(7);
    sel(B_X); sel(B_B);
    check("no empty slot: it says so and changes nothing", saying("NO EMPTY SLOT") && named(7, "MINE"));
    surprise();
    mode = M_CHAIN; sel(B_X); tap_b(B_Y);
    check("a surprise with every slot taken: it asks", mode == M_PATCHES && saying("REPLACES"));

    puts("AFTER A RESTART");
    snprintf(mine, sizeof(mine), "%s", scratch_name);
    engine_get(kept);
    save_state();
    scratch = 0; scratch_name[0] = 0;
    check("an unsaved surprise is still one", load_state() && scratch && !strcmp(scratch_name, mine));
    load_patch(0); save_state();
    check("a patch is a patch", load_state() && !scratch);
}

static void quit_test(void)
{
    puts("QUITTING");
    mode = M_CHAIN; running = 1;
    sel(B_START);
    check("nothing recorded: it just quits", !running);
    running = 1;
    tap_b(B_L1);
    hear(6);
    check("CATCH is ready", mode == M_CATCH && catch_state() == CATCH_READY);
    sel(B_START);
    check("ready, no take: it just quits", !running);
    running = 1; wait_s(5);
    tap_b(B_A); hear(3);
    sel(B_START);
    check("recording: it asks", running && catch_state() == CATCH_REC && saying("NOT SAVED"));
    wait_s(5);
    tap_b(B_A);
    check("a take", catch_state() == CATCH_TAKE && catch_take_seconds() > 2.5f);
    sel(B_START);
    check("not saved: it asks", running && saying("NOT SAVED"));
    press(B_SELECT); press(B_B); release(B_B);
    check("another button isn't a yes", running && mode == M_CATCH);
    release(B_SELECT);
    wait_s(5);
    tap_b(B_R1);
    check("back in the rack, the take waits", mode == M_CHAIN && catch_state() == CATCH_TAKE);
    engine_set_mute(1);
    sel(B_START);
    check("quitting from there asks too", running && saying("TAKE ISN'T SAVED"));
    engine_set_mute(0);
    sel(B_START);
    check("and again: it quits", !running);
    running = 1; wait_s(5);
    tap_b(B_L1);
    tap_b(B_START);
    char m[160];
    check("START saves it", catch_just_saved(m, sizeof(m)) > 0 && catch_take_kept());
    sel(B_START);
    check("saved: it just quits", !running);
    running = 1; wait_s(5);

    puts("CATCH'S GUIDE");
    int st = catch_state();
    press(B_SELECT);
    check("Select is held, and nothing else happens", select_down_t >= 0 && !select_used && catch_state() == st && mode == M_CATCH);
    help_on = 1;                       /* as the main loop does after 0.6 s */
    press(B_A); release(B_A);
    check("a button closes it and does nothing else", !help_on && select_used && !catch_playing());
    help_on = 1; release(B_SELECT);
    check("letting go closes it", !help_on);
    tap_b(B_R1);
}

int main(void)
{
    char dir[] = "/tmp/skiff-press-XXXXXX";
    if (!mkdtemp(dir) || chdir(dir)) return 1;
    mkdir("CATCH", 0755);
    setenv("SKIFF_CATCH_DIR", "CATCH", 1);
    engine_init(48000);
    patch_init("patches.txt");
    load_patch(0);
    patches_test();
    quit_test();
    puts(fails ? "SOMETHING'S WRONG" : "all good");
    return fails != 0;
}
