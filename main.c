/* SKIFF - a portable effects box for the TrimUI Brick.
 * Synth in through a USB-C audio adapter, six chainable effects, out to
 * headphones or a speaker. This file is the shell: settings, buttons, screen. */
#include <SDL.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <math.h>
#include <unistd.h>
#include "engine.h"
#include "audio.h"
#include "patch.h"
#include "screen.h"
#include "log.h"
#include "surprise.h"
#include "battery.h"
#include "linemix.h"
#include "volmon.h"
#include "volkeys.h"
#include "view.h"
#include "platform.h"
#include "warp.h"
#include "mictest.h"
#include "catch.h"

#define VERSION "3.17.0"

enum { B_UP, B_DOWN, B_LEFT, B_RIGHT, B_A, B_B, B_X, B_Y,
       B_L1, B_R1, B_L2, B_R2, B_START, B_SELECT, B_MENU, B_COUNT };
static const char *BNAME[B_COUNT] = { "up","down","left","right","a","b","x","y",
                                      "l1","r1","l2","r2","start","select","menu" };

static volatile int running = 1;
static int held[B_COUNT];
static int nintendo_labels = 1;
static int raw_btn[B_COUNT];
static int raw_l2_axis = 2, raw_r2_axis = 5;

/* the sticks (Brick Pro, Xbox pads): the left one moves like the D-pad, the right one is WARP */
static float stick_lx, stick_ly, stick_rx, stick_ry;   /* -1..1, right and down positive */
static int stick_dir = -1;                              /* the direction the left stick is holding */
static int warp_held;                                   /* latched by clicking the right stick */
static float warp_x, warp_y;
static double warp_seen_t = -10;
static int sticks_seen;                                  /* this pad has sticks: the guide mentions them */
static int stock;                                        /* the stock TrimUI system (Brick Pro) */
/* gesture loop: hold the left stick click while moving the right stick, let go, and it repeats */
#define GEST_MAX 300
static float gest_x[GEST_MAX], gest_y[GEST_MAX];
static int gest_n, gest_i, gest_rec, gest_play;
static int l3_down;                                      /* 2: its gesture is already looping, so letting go does nothing more */
static double l3_t;

/* A pad SDL doesn't know (the stock TrimUI system): taught once by the button
 * setup, kept in pad.cfg. Each control is a button, a hat direction or an axis. */
enum { SRC_NONE, SRC_BTN, SRC_HAT, SRC_AXIS };
typedef struct { int type, idx, val, base; } Src;
enum { P_LX = B_COUNT, P_LY, P_RX, P_RY, P_R3, P_L3, P_COUNT };
static const char *PNAME[P_COUNT] = { "up","down","left","right","a","b","x","y",
                                      "l1","r1","l2","r2","start","select","menu",
                                      "lx","ly","rx","ry","r3","l3" };
static Src pmap[P_COUNT];
static int pad_learned, learn_force;
static AudioConfig acfg = { 48000, 512, "auto", "auto" };
static char audio_driver[32] = "auto";

static Uint64 perf0;
static double clock_now(void) { return (double)(SDL_GetPerformanceCounter() - perf0) / (double)SDL_GetPerformanceFrequency(); }

/* what's saved between runs */
static int cur_patch = 0, brightness = 2, input_mode = INPUT_AUTO;
static float trim_db = 0, patch_level = 0;
#define VOL_STEPS 20
/* the volume buttons, on the adapter: 0..VOL_STEPS. Not remembered: every launch
 * starts at half, so it can't open loud */
static int adapter_vol = VOL_STEPS / 2;
static float adapter_gain(void) { float k = (float)adapter_vol / VOL_STEPS; return k * k; }
static int state_dirty;
static double state_save_at;

/* screen state */
static int sel_slot, sel_param_of[NSLOTS];
static int mode = M_CHAIN;
static int menu_sel, remove_confirm, move_from;
static int pick_cat, pick_item;
static int patch_sel;
static double save_confirm_until;
static int over_slot = -1;             /* MEMORY: Y was pressed once on this slot, which has a patch in it */
static double over_until;
/* Surprise me: an unsaved chain with its own name */
static int scratch;
static char scratch_name[PATCH_NAME];
/* naming keyboard */
enum { NAME_SAVE, NAME_RENAME };
static int name_purpose, name_slot, key_row, key_col;
static char name_buf[PATCH_NAME], name_title[64];
/* battery */
static int battery = -1, charging;
static double battery_next;
static int help_on;
/* VIEW: style, colours, drift, and easing in when the rack is left alone */
static int view_style = 0, view_palette = 0, view_drift = 0, view_auto = 0, view_bar_pinned = 0;
static int view_idle_minutes = 3;
static int volume_popup = 1;   /* the volume cue when the Brick's volume buttons are used */
static double view_bar_until, last_input_t, drift_next;
static double select_down_t = -1;
static int select_used;
static char toast[64];
static float toast_t;
/* Raspberry Pi box: Select + Start asks before powering off; the chip's health */
static int poweroff_ask, exit_code;
static float chip_temp = -1;
static int low_power, slowed;
static double health_next, warned_power_t = -1e9, warned_heat_t = -1e9;

/* hold-to-repeat */
static int rep_btn = -1, rep_count;
static double rep_next;

/* tap tempo */
static double taps[4];
static int ntaps, tap_slot = -1;

static void on_signal(int s) { (void)s; running = 0; }

static void say(const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    vsnprintf(toast, sizeof(toast), fmt, ap);
    va_end(ap);
    toast_t = 2.4f;
}

static void mark_dirty(void) { if (!state_dirty) { state_dirty = 1; state_save_at = clock_now() + 4.0; } }

/* ---------- settings ---------- */

static void load_config(void)
{
    int def[B_COUNT] = { -1, -1, -1, -1, 1, 0, 3, 2, 4, 5, -1, -1, 7, 6, 8 };
    memcpy(raw_btn, def, sizeof(def));
    FILE *f = fopen("controls.cfg", "r");
    if (!f) return;
    char line[200];
    while (fgets(line, sizeof(line), f)) {
        char k[32], v[128];
        if (line[0] == '#' || sscanf(line, " %31[^= ] = %127[^\n]", k, v) != 2) continue;
        char *e = v + strlen(v);
        while (e > v && (e[-1] == ' ' || e[-1] == '\r')) *--e = 0;
        if (!strcmp(k, "labels")) nintendo_labels = !strncmp(v, "nintendo", 8);
        else if (!strcmp(k, "raw_l2_axis")) raw_l2_axis = atoi(v);
        else if (!strcmp(k, "raw_r2_axis")) raw_r2_axis = atoi(v);
        else if (!strcmp(k, "sample_rate")) acfg.rate = atoi(v);
        else if (!strcmp(k, "buffer")) acfg.frames = atoi(v);
        else if (!strcmp(k, "input_device")) snprintf(acfg.in_dev, sizeof(acfg.in_dev), "%s", v);
        else if (!strcmp(k, "output_device")) snprintf(acfg.out_dev, sizeof(acfg.out_dev), "%s", v);
        else if (!strcmp(k, "view_idle_minutes")) view_idle_minutes = atoi(v) < 0 ? 0 : atoi(v);
        else if (!strcmp(k, "volume_popup")) volume_popup = atoi(v) != 0;
        else if (!strcmp(k, "learn_pad")) learn_force = atoi(v) != 0;
        else if (!strcmp(k, "audio_driver")) snprintf(audio_driver, sizeof(audio_driver), "%s", v);
        else if (!strncmp(k, "raw_", 4))
            for (int i = 0; i < B_COUNT; i++) if (!strcmp(k + 4, BNAME[i])) raw_btn[i] = atoi(v);
    }
    fclose(f);
}

static SlotSpec aud_keep[NSLOTS];      /* your rack */
static int aud_patch = -1;             /* the patch being tried; -1: your rack */
static int aud_muted, aud_used;        /* the rack's mute before CATCH / the take went through it */

static void save_state(void)
{
    FILE *f = fopen("state.txt.tmp", "w");
    if (!f) return;
    fprintf(f, "patch %d\ntrim %.1f\npatch_level %.1f\ninput %d\nbrightness %d\noutput %s\n", cur_patch + 1, trim_db, patch_level, input_mode, brightness, audio_output_pref());
    fprintf(f, "view_style %d\nview_palette %d\nview_drift %d\n", view_style, view_palette, view_drift);
    fprintf(f, "warp_mode %d\n", warp_mode());
    if (scratch) fprintf(f, "scratch %s\n", scratch_name);   /* a surprise that isn't saved yet is still one next time */
    fx_favs_write(f);
    SlotSpec spec[NSLOTS];
    engine_get(spec);
    if (aud_patch >= 0) memcpy(spec, aud_keep, sizeof(spec));
    for (int i = 0; i < NSLOTS; i++) patch_write_slot(f, i, &spec[i]);
    fflush(f);
    fclose(f);
    rename("state.txt.tmp", "state.txt");
    state_dirty = 0;
}

/* returns 1 if the saved chain was restored */
static int load_state(void)
{
    FILE *f = fopen("state.txt", "r");
    if (!f) return 0;
    char line[256];
    SlotSpec spec[NSLOTS];
    memset(spec, 0, sizeof(spec));
    int chain = 0;
    char unsaved[PATCH_NAME] = "";
    while (fgets(line, sizeof(line), f)) {
        char k[32]; float v; int idx; SlotSpec s;
        if (patch_parse_slot(line, &idx, &s)) { spec[idx] = s; chain = 1; continue; }
        if (!strncmp(line, "scratch ", 8)) {
            snprintf(unsaved, sizeof(unsaved), "%.*s", PATCH_NAME - 1, line + 8);
            unsaved[strcspn(unsaved, "\r\n")] = 0;
            continue;
        }
        if (!strncmp(line, "favs ", 5)) { fx_favs_read(line + 5); continue; }
        if (!strncmp(line, "output ", 7)) {   /* the output chosen with Select + Y */
            snprintf(acfg.out_dev, sizeof(acfg.out_dev), "%.95s", line + 7);
            acfg.out_dev[strcspn(acfg.out_dev, "\r\n")] = 0;
            continue;
        }
        if (sscanf(line, "%31s %f", k, &v) != 2) continue;
        if (!strcmp(k, "patch")) cur_patch = (int)v - 1;
        else if (!strcmp(k, "trim")) trim_db = v;
        else if (!strcmp(k, "patch_level")) patch_level = v;
        else if (!strcmp(k, "input")) input_mode = (int)v;
        else if (!strcmp(k, "brightness")) brightness = (int)v;
        else if (!strcmp(k, "warp_mode")) warp_set_mode((int)v);
        else if (!strcmp(k, "view_style")) view_style = (int)v;
        else if (!strcmp(k, "view_palette")) view_palette = (int)v;
        else if (!strcmp(k, "view_drift")) view_drift = v != 0;
    }
    fclose(f);
    if (cur_patch < 0 || cur_patch >= NPATCHES) cur_patch = 0;
    if (input_mode < 0 || input_mode >= INPUT_MODES) input_mode = INPUT_AUTO;
    if (brightness < 0 || brightness > 4) brightness = 2;
    if (view_style < 0 || view_style >= VIEW_STYLES) view_style = 0;
    if (view_palette < 0 || view_palette >= VIEW_PALETTES) view_palette = 0;
    if (chain) engine_load(spec);
    if (chain && unsaved[0]) { scratch = 1; snprintf(scratch_name, sizeof(scratch_name), "%s", unsaved); }
    return chain;
}

/* ---------- actions ---------- */

static const FxDef *sel_fx(void) { return engine_fx(sel_slot); }
static int sel_param(void) { return sel_param_of[sel_slot]; }

static void load_patch(int i)
{
    const Patch *p = patch_get(i);
    if (!p || !p->used) { say("PATCH %02d IS EMPTY", i + 1); return; }
    engine_load(p->slot);
    patch_level = p->level_db;
    engine_set_patch_level(patch_level);
    cur_patch = i;
    scratch = 0;
    save_confirm_until = 0;
    memset(sel_param_of, 0, sizeof(sel_param_of));
    say("%02d %s", i + 1, p->name);
    mark_dirty();
}

static void step_patch(int dir)
{
    for (int k = 1; k <= NPATCHES; k++) {
        int i = (cur_patch + dir * k + NPATCHES) % NPATCHES;
        if (patch_get(i)->used) { load_patch(i); return; }
    }
}

/* save the chain into slot i; name NULL keeps that slot's name (or makes one up) */
static void save_patch_named(int i, const char *given)
{
    SlotSpec spec[NSLOTS];
    engine_get(spec);
    const Patch *p = patch_get(i);
    char name[PATCH_NAME] = "";
    if (given && *given) snprintf(name, sizeof(name), "%s", given);
    else if (scratch) snprintf(name, sizeof(name), "%s", scratch_name);
    else if (i == cur_patch && p->used) snprintf(name, sizeof(name), "%s", p->name);
    patch_store(i, spec, name, patch_level);
    cur_patch = i;
    scratch = 0;
    say("SAVED AS %02d %s", i + 1, patch_get(i)->name);
    mark_dirty();
}

static void save_patch(int i) { save_patch_named(i, NULL); }

/* MEMORY opens on the patch you're on. A surprise isn't any patch yet, so it
 * opens on an empty slot, ready for Y. */
static void open_memory(void)
{
    int empty = scratch ? patch_first_free() : -1;
    mode = M_PATCHES;
    patch_sel = empty >= 0 ? empty : cur_patch;
    over_slot = -1;
}

/* Select + B in MEMORY: the preset that came in this slot. A patch of yours
 * there moves to an empty slot. */
static void bring_back(int i)
{
    int to = patch_restore(i);
    if (to == RESTORE_NONE) { say("SLOTS 51-100 ARE YOURS: NO PRESET HERE"); return; }
    if (to == RESTORE_SAME) { say("%02d IS ALREADY THE ORIGINAL", i + 1); return; }
    if (to == RESTORE_NO_ROOM) { say("NO EMPTY SLOT TO MOVE YOUR %02d TO", i + 1); return; }
    if (to == i) say("%02d %s IS BACK", i + 1, patch_get(i)->name);
    else {
        if (cur_patch == i) cur_patch = to;   /* you were on yours: you still are */
        say("%02d %s IS BACK. YOURS IS NOW %02d", i + 1, patch_get(i)->name, to + 1);
    }
    toast_t = 5.f;
    mark_dirty();
}

/* ---------- naming keyboard ---------- */

static void open_naming(int purpose, int slot)
{
    name_purpose = purpose;
    name_slot = slot;
    const Patch *p = patch_get(slot);
    name_buf[0] = 0;
    if (purpose == NAME_RENAME) {
        snprintf(name_buf, sizeof(name_buf), "%s", p->name);
        snprintf(name_title, sizeof(name_title), "RENAME %02d", slot + 1);
    } else {
        if (scratch) snprintf(name_buf, sizeof(name_buf), "%s", scratch_name);
        else if (slot == cur_patch && p->used) snprintf(name_buf, sizeof(name_buf), "%s", p->name);
        else { SlotSpec spec[NSLOTS]; engine_get(spec); patch_auto_name(spec, name_buf, sizeof(name_buf)); }
        if (p->used && (scratch || slot != cur_patch)) snprintf(name_title, sizeof(name_title), "SAVE TO %02d (REPLACES %.18s)", slot + 1, p->name);
        else snprintf(name_title, sizeof(name_title), "SAVE TO %02d", slot + 1);
    }
    key_row = 0; key_col = 0;
    mode = M_NAME;
}

static void naming_done(void)
{
    int n = (int)strlen(name_buf);
    while (n > 0 && name_buf[n - 1] == ' ') name_buf[--n] = 0;   /* no trailing spaces */
    if (name_purpose == NAME_RENAME) {
        if (n == 0) { say("A NAME NEEDS AT LEAST ONE LETTER"); return; }
        patch_rename(name_slot, name_buf);
        say("RENAMED %02d %s", name_slot + 1, name_buf);
        mode = M_PATCHES;
    } else {
        save_patch_named(name_slot, n ? name_buf : NULL);
        mode = M_CHAIN;
    }
}

static void naming_press(int b)
{
    int len = (int)strlen(name_buf);
    switch (b) {
    case B_UP:    key_row = (key_row + KB_ROWS - 1) % KB_ROWS; break;
    case B_DOWN:  key_row = (key_row + 1) % KB_ROWS; break;
    case B_LEFT:
        if (key_row == KB_ROWS - 1) { static const int start[3] = { 0, 4, 7 }; key_col = start[(kb_group(key_col) + 2) % 3]; }
        else key_col = (key_col + KB_COLS - 1) % KB_COLS;
        break;
    case B_RIGHT:
        if (key_row == KB_ROWS - 1) { static const int start[3] = { 0, 4, 7 }; key_col = start[(kb_group(key_col) + 1) % 3]; }
        else key_col = (key_col + 1) % KB_COLS;
        break;
    case B_A:
        if (key_row < KB_ROWS - 1) {
            if (len < PATCH_NAME - 1) { name_buf[len] = KB_KEYS[key_row][key_col]; name_buf[len + 1] = 0; }
        } else switch (kb_group(key_col)) {
            case 0: if (len < PATCH_NAME - 1 && len > 0) { name_buf[len] = ' '; name_buf[len + 1] = 0; } break;
            case 1: if (len > 0) name_buf[len - 1] = 0; break;
            default: naming_done(); break;
        }
        break;
    case B_B:     if (len > 0) name_buf[len - 1] = 0; break;
    case B_START: naming_done(); break;
    case B_Y:     mode = M_PATCHES; break;
    }
}

static void surprise(void)
{
    SlotSpec spec[NSLOTS];
    float lv;
    surprise_make(spec, &lv, scratch_name, sizeof(scratch_name), (unsigned)SDL_GetPerformanceCounter(), (float)acfg.rate);
    engine_load(spec);
    patch_level = lv;
    engine_set_patch_level(lv);
    scratch = 1;
    save_confirm_until = 0;
    memset(sel_param_of, 0, sizeof(sel_param_of));
    say("SURPRISE: %s  (Y TO SAVE)", scratch_name);
    mark_dirty();
}

static void adjust(int dir, int count)
{
    const FxDef *d = sel_fx();
    if (!d) return;
    int p = sel_param();
    const ParamDef *pd = &d->p[p];
    float step = fx_param_step(pd);
    if (!fx_param_is_discrete(pd)) step *= count < 6 ? 1.f : count < 16 ? 2.f : 4.f;
    engine_set_knob(sel_slot, p, engine_knob(sel_slot, p) + dir * step);
    mark_dirty();
}

static void nudge_trim(int dir)
{
    trim_db = fmaxf(-24.f, fminf(36.f, trim_db + dir));
    engine_set_trim(trim_db);
    say("INPUT TRIM %+d DB", (int)trim_db);
    mark_dirty();
}

static void tap(double now)
{
    const FxDef *d = sel_fx();
    const ParamDef *p = &d->p[d->tap_param];
    double maxgap = (p->unit == UNIT_MS ? p->max / 1000.0 : p->max) * 1.2;
    if (tap_slot != sel_slot || ntaps == 0 || now - taps[ntaps - 1] > maxgap) ntaps = 0;
    tap_slot = sel_slot;
    if (ntaps == 4) { memmove(taps, taps + 1, sizeof(double) * 3); ntaps = 3; }
    taps[ntaps++] = now;
    if (ntaps < 2) { say("TAP AGAIN"); return; }
    double gap = (taps[ntaps - 1] - taps[0]) / (ntaps - 1);
    float v = (float)(p->unit == UNIT_MS ? gap * 1000.0 : gap);
    engine_set_knob(sel_slot, d->tap_param, fx_param_knob(p, v));
    char buf[24];
    fx_param_format(p, engine_knob(sel_slot, d->tap_param), buf, sizeof(buf));
    say("%s %s", p->name, buf);
    mark_dirty();
}

/* ---------- modes ----------
 * CHAIN     pick a slot with Left/Right
 * MENU      what to do with that slot: settings, change, move, on/off, remove
 * SETTINGS  Up/Down pick a setting, Left/Right turn it
 * MOVE      Left/Right carry the effect, A drop, B put it back
 * PICKER    choose an effect for the slot
 * PATCHES   load / save patches */

static void open_picker(void)
{
    const FxDef *d = sel_fx();
    mode = M_PICKER;
    pick_cat = d ? d->category : 0;
    pick_item = 0;
    if (d) {
        const FxDef *list[32];
        int n = fx_in_category(pick_cat, list, 32);
        for (int i = 0; i < n; i++) if (list[i] == d) pick_item = i;
    }
}

static int picker_count(void)
{
    const FxDef *list[32];
    return fx_in_category(pick_cat, list, 32);
}

static void picker_choose(void)
{
    const FxDef *list[32];
    int n = fx_in_category(pick_cat, list, 32);
    if (pick_item >= n) return;
    const FxDef *def = list[pick_item];
    if (def != sel_fx()) {
        if (!engine_set_fx(sel_slot, def)) { say("NOT ENOUGH MEMORY FOR THAT"); return; }
        sel_param_of[sel_slot] = 0;
        say("SLOT %d: %s", sel_slot + 1, def->name);
        mark_dirty();
    }
    mode = M_SETTINGS;   /* straight on to shaping it */
}

/* Select + Y switches between the outputs: ADAPTER and BRICK */
static void next_output(void)
{
    OutChoice o[MAX_OUTS];
    int n = audio_outputs(o, MAX_OUTS);
    if (n <= 1) { say("ONLY ONE OUTPUT FOUND"); return; }
    audio_choose_output(o[(audio_output_current(o, n) + 1) % n].key);
    AudioStatus a;
    audio_status(&a);
    if (!a.out_ok) say("THAT OUTPUT WOULDN'T OPEN");
    else say("OUTPUT: %s (%.28s)", a.out_label, a.out_name);
    mark_dirty();
}

/* On the adapter SKIFF does the volume itself: the adapter's own volume is put
 * all the way up and the volume buttons turn SKIFF's sound. Only where the
 * buttons can be read, or there would be no way to turn it down. The adapter's
 * old volume comes back on the speaker and on quitting. */
static void adapter_tick(const AudioStatus *a, double now)
{
    static char seen[96], applied[96];
    static double since;
    int mine = a->out_ok && !strcmp(a->out_label, "ADAPTER") && volkeys_found();
    audio_set_volume(mine ? adapter_gain() : 1.f);
    if (!mine || strncmp(a->out_key, "alsa:", 5) != 0) {
        seen[0] = 0;
        if (a->out_ok && applied[0]) {   /* switched away: put it back, if it's still plugged in */
            char path[128];
            snprintf(path, sizeof(path), "/proc/asound/%s", applied + 5);
            if (access(path, F_OK) == 0) line_mix_restore();
        }
        applied[0] = 0;
        return;
    }
    if (strcmp(seen, a->out_key) != 0) { snprintf(seen, sizeof(seen), "%s", a->out_key); since = now; applied[0] = 0; }
    /* a moment first, so SKIFF's own volume is down before the adapter goes up */
    if (applied[0] || now - since < 0.25) return;
    line_mix_full(a->out_key + 5);
    snprintf(applied, sizeof(applied), "%s", a->out_key);
}

static void toggle_slot(void)
{
    const FxDef *d = sel_fx();
    if (!d) return;
    engine_set_on(sel_slot, !engine_on(sel_slot));
    say("%s %s", d->name, engine_on(sel_slot) ? "ON" : "OFF");
    mark_dirty();
}

static void slot_action(double now)
{
    const FxDef *d = sel_fx();
    if (!d) return;
    if (d->act) {
        if (!engine_on(sel_slot)) { engine_set_on(sel_slot, 1); mark_dirty(); }
        engine_action(sel_slot);
    } else if (d->tap_param >= 0) tap(now);
}

/* carry the selected effect one place along the chain */
static void carry(int dir)
{
    int to = sel_slot + dir;
    if (to < 0 || to >= NSLOTS) return;
    engine_swap(sel_slot, to);
    int t = sel_param_of[sel_slot]; sel_param_of[sel_slot] = sel_param_of[to]; sel_param_of[to] = t;
    sel_slot = to;
    mark_dirty();
}

static void menu_do(void)
{
    const FxDef *d = sel_fx();
    switch (menu_sel) {
    case MENU_SETTINGS: mode = M_SETTINGS; break;
    case MENU_CHANGE:   open_picker(); break;
    case MENU_MOVE:     mode = M_MOVE; move_from = sel_slot; break;
    case MENU_ONOFF:    toggle_slot(); mode = M_CHAIN; break;
    case MENU_REMOVE:
        if (!remove_confirm) { remove_confirm = 1; return; }
        engine_set_fx(sel_slot, NULL);
        say("%s REMOVED", d ? d->name : "EFFECT");
        mark_dirty();
        mode = M_CHAIN;
        break;
    }
    remove_confirm = 0;
}

/* ---------- VIEW ---------- */

static void open_view(double now, int by_itself)
{
    mode = M_VIEW;
    view_auto = by_itself;
    view_bar_pinned = 0;
    view_bar_until = by_itself ? 0 : now + 4.0;
    drift_next = now + 180.0;
}

/* drift: now and then, ease to another style and colour */
static void view_tick(double now)
{
    if (mode != M_VIEW || !view_drift || now < drift_next) return;
    drift_next = now + 180.0;
    int s = view_style;
    while (s == view_style) s = rand() % VIEW_STYLES;
    view_style = s;
    view_palette = rand() % VIEW_PALETTES;
}

/* ---------- CATCH (the tab left of the rack) ---------- */

static void start_repeat(int b, double now);

/* Hearing a take through effects. The rack as you left it is kept aside while
 * you try patches, and put back when you leave CATCH; nothing here touches the
 * saved state. */
static int aud_something_on(const SlotSpec s[NSLOTS])
{
    for (int i = 0; i < NSLOTS; i++) if (s[i].def && s[i].on) return 1;
    return 0;
}

/* your rack, whether or not a patch is standing in for it right now */
static void aud_rack(SlotSpec out[NSLOTS])
{
    if (aud_patch >= 0) memcpy(out, aud_keep, sizeof(aud_keep));
    else engine_get(out);
}

/* fade whatever is sounding, then stop the take: cutting it dead would click.
 * Through the effects, the output stays faded until engine_load or engine_duck(0). */
static void aud_quiet(void)
{
    if (catch_through()) engine_duck(1);
    else if (catch_playing()) catch_fade_out();
    else return;
    SDL_Delay(40);
    catch_stop_play();
}

/* put a patch (or -1: your rack) in the take's way. The effects always start
 * fresh: no old tails. */
static void aud_load(int patch)
{
    SlotSpec spec[NSLOTS];
    aud_rack(spec);
    if (aud_patch < 0) memcpy(aud_keep, spec, sizeof(aud_keep));
    if (patch >= 0) memcpy(spec, patch_get(patch)->slot, sizeof(spec));
    aud_quiet();
    engine_set_trim(0);                /* the rack's input trim is for the synth, not the take */
    engine_set_mute(0);
    engine_load(spec);
    engine_set_patch_level(patch >= 0 ? patch_get(patch)->level_db : patch_level);
    aud_patch = patch;
    aud_used = 1;
    catch_set_through(1);              /* after loading, so nothing left in the old effects gets out */
}

static void aud_play(int patch) { aud_load(patch); catch_play_start(); }

/* the effects in a saved file's name: fx07 is patch 07, rack is your own, and a
 * surprise goes by its name, the same one the rack shows */
static const char *aud_tag(void)
{
    static char tag[PATCH_NAME];
    if (aud_patch >= 0) snprintf(tag, sizeof(tag), "fx%02d", aud_patch + 1);
    else if (scratch && scratch_name[0]) {
        int i = 0;
        for (; scratch_name[i] && i < (int)sizeof(tag) - 1; i++) {
            char ch = scratch_name[i];
            tag[i] = ch >= 'A' && ch <= 'Z' ? (char)(ch + 32) : (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') ? ch : '_';
        }
        tag[i] = 0;
    }
    else snprintf(tag, sizeof(tag), "rack");
    return tag;
}

/* START with effects on: play the take once and keep what comes out */
static double print_t = -10;
static void aud_print(double now)
{
    if (catch_saving()) { say("STILL SAVING..."); return; }
    aud_load(aud_patch);
    catch_print_start(aud_tag());
    print_t = now;
    toast_t = 0;
}

static void aud_print_cancel(void)
{
    aud_quiet();
    catch_print_cancel();
    say("CANCELLED - NOTHING SAVED");
}

/* main loop: once the last echo is in, hand it to the card */
static void aud_print_tick(void)
{
    if (catch_print_state() != PRINT_DONE) return;
    aud_quiet();                       /* a drone would come back when the printing lets go */
    catch_print_save();
}

static void aud_off(void)
{
    if (!catch_through()) return;
    aud_quiet();
    catch_set_through(0);
    engine_duck(0);
}

/* put everything back as it was before CATCH borrowed the rack */
static void aud_restore(void)
{
    aud_off();
    if (aud_used) {
        SlotSpec mine[NSLOTS];          /* your rack, without the take's leftover tails */
        aud_rack(mine);
        engine_load(mine);
        engine_set_patch_level(patch_level);
        aud_patch = -1;
    }
    aud_used = 0;
    engine_set_trim(trim_db);
    engine_set_mute(aud_muted);
}

/* Side 2, Left / Right: the patches in a ring, with your rack as a stop of its own
 * right after the patch it came from. Stops that would sound dry are skipped, and so
 * is that patch if the rack is still exactly it: the two would sound the same. */
static void aud_step(int dir)
{
    SlotSpec mine[NSLOTS];
    aud_rack(mine);
    int rack_at = cur_patch + 1, ring = NPATCHES + 1;   /* ring places: 0..cur_patch, the rack, then the rest */
    int at = aud_patch < 0 ? rack_at : aud_patch < rack_at ? aud_patch : aud_patch + 1;
    for (int k = 1; k < ring; k++) {
        int to = (at + dir * k + ring) % ring;
        if (to == rack_at) {
            if (!aud_something_on(mine)) continue;
            aud_play(-1);
            return;
        }
        int i = to < rack_at ? to : to - 1;
        const Patch *p = patch_get(i);
        if (!p->used || !aud_something_on(p->slot) || (i == cur_patch && patch_same(p, mine))) continue;
        aud_play(i);
        return;
    }
}

/* Y on side 1: over to the effects. With nothing on in your rack it would sound
 * dry, so the next patch that does something is used instead. */
static void aud_start(void)
{
    SlotSpec mine[NSLOTS];
    aud_rack(mine);
    if (aud_patch < 0 && !aud_something_on(mine)) aud_step(1);
    if (!catch_through()) aud_play(aud_patch);
}

/* Side 2, Up / Down: surprises. A surprise takes your rack's place, so it's there to
 * save as a patch after leaving CATCH. The chains are kept in a row with your own
 * rack first: Down steps back through them, all the way to your rack if you like. */
typedef struct { SlotSpec slot[NSLOTS]; float level; int scratch; char name[PATCH_NAME]; } RackKeep;
#define MAX_ROLLS 32
static RackKeep rolls[MAX_ROLLS];
static int nrolls, roll_at;            /* 0 rolls: none since entering CATCH */

static void aud_take_rack(int at)
{
    const RackKeep *k = &rolls[roll_at = at];
    memcpy(aud_keep, k->slot, sizeof(aud_keep));
    aud_patch = cur_patch;             /* any patch: aud_keep is your rack now, not what's loaded */
    patch_level = k->level;
    scratch = k->scratch;
    snprintf(scratch_name, sizeof(scratch_name), "%s", k->name);
    memset(sel_param_of, 0, sizeof(sel_param_of));
    aud_play(-1);
    mark_dirty();
}

static int roll_named(const char *name)
{
    for (int i = 0; i < nrolls; i++) if (rolls[i].scratch && !strcmp(rolls[i].name, name)) return 1;
    return 0;
}

static void aud_surprise(void)
{
    toast_t = 0;
    if (aud_patch < 0 && roll_at < nrolls - 1) { aud_take_rack(roll_at + 1); return; }   /* you'd stepped back */
    if (nrolls == 0) {                 /* the first: remember your own rack */
        RackKeep *k = &rolls[0];
        aud_rack(k->slot);
        k->level = patch_level;
        k->scratch = scratch;
        snprintf(k->name, sizeof(k->name), "%s", scratch_name);
        nrolls = 1;
    }
    if (nrolls == MAX_ROLLS) {         /* full: the oldest surprise goes, never your rack */
        memmove(&rolls[1], &rolls[2], (MAX_ROLLS - 2) * sizeof(rolls[0]));
        nrolls--;
    }
    RackKeep *k = &rolls[nrolls];
    unsigned seed = (unsigned)SDL_GetPerformanceCounter();
    int tries = 0;                     /* names mark what's saved, so no two alike */
    do surprise_make(k->slot, &k->level, k->name, sizeof(k->name), seed + 7919u * (unsigned)tries, (float)acfg.rate);
    while (roll_named(k->name) && ++tries < 5);
    k->scratch = 1;
    nrolls++;
    aud_take_rack(nrolls - 1);
}

static void aud_surprise_back(void)
{
    toast_t = 0;
    if (nrolls == 0) { say("UP ROLLS A SURPRISE"); return; }
    if (aud_patch >= 0) aud_take_rack(roll_at);   /* from a patch: back to where you were */
    else if (roll_at > 0) aud_take_rack(roll_at - 1);
    else say("THIS IS YOUR OWN RACK");
}

/* the take has ended but its echoes haven't: asked once per frame, for the screen */
static int aud_ringing(double now)
{
    static double heard = -10;
    if (!catch_through()) { heard = -10; return 0; }
    float l[1024], r[1024], pk = 0;
    engine_scope(l, r, 1024);
    for (int i = 0; i < 1024; i++) pk = fmaxf(pk, fmaxf(fabsf(l[i]), fabsf(r[i])));
    if (pk > 0.0003f) heard = now;     /* -70 dB */
    return !catch_playing() && now - heard < 0.8;   /* held a little, to bridge the gaps between echoes */
}

/* Listening to the mic on headphones, before and while recording: off, dry, or
 * through the same effects as side 2, with the same patches and surprises. It's
 * off each time CATCH opens, as a speaker in the adapter would howl. */
enum { LISTEN_OFF, LISTEN_DRY, LISTEN_FX };
static int listen;

static void listen_to(int how)
{
    if (catch_listening()) { catch_listen(0); SDL_Delay(60); }   /* ease out first: nothing clicks */
    if (how == LISTEN_FX) { if (!catch_through()) aud_start(); }
    else aud_off();
    listen = how;
    catch_listen(how != LISTEN_OFF);
}

static void listen_next(void)
{
    AudioStatus a;
    audio_status(&a);
    toast_t = 0;
    if (listen == LISTEN_OFF && (!a.out_ok || strcmp(a.out_label, "ADAPTER"))) {
        say("TO LISTEN, SET THE RACK'S OUTPUT TO ADAPTER");
        return;
    }
    int how = (listen + 1) % 3;
    listen_to(how);
    if (how == LISTEN_DRY) say("LISTENING: HEADPHONES ONLY");
    else if (how == LISTEN_OFF) say("NOT LISTENING");
}

/* main loop */
static void listen_tick(const AudioStatus *a)
{
    int howl = catch_howled();
    if (listen == LISTEN_OFF || (!howl && (!a->out_ok || !strcmp(a->out_label, "ADAPTER")))) return;
    if (catch_state() == CATCH_TAKE) { listen = LISTEN_OFF; catch_listen(0); }   /* leave the take on the side it's on */
    else listen_to(LISTEN_OFF);
    if (howl) { say("STOPPED: TOO LOUD. IS IT A SPEAKER?"); toast_t = 5.f; }
}

static void enter_catch(void)
{
    listen = LISTEN_OFF;
    catch_open((float)acfg.rate);
    nlog("catch: takes are saved to %s", catch_save_dir());
    aud_muted = engine_muted();
    nrolls = roll_at = 0;
    mode = M_CATCH;
}

static void leave_catch(int to)
{
    if (catch_listening()) { catch_listen(0); SDL_Delay(60); }
    listen = LISTEN_OFF;
    aud_restore();
    catch_close();
    if (nrolls && roll_at > 0) say("%s IS IN YOUR RACK: SELECT + X, THEN Y SAVES IT", scratch_name);
    nrolls = roll_at = 0;
    mode = to;
}

/* quitting now would lose a recording: one being made, being saved with effects,
 * or waiting in CATCH (it stays there while you're in the other tabs) */
static int take_at_risk(void)
{
    if (catch_print_state() != PRINT_IDLE || catch_state() == CATCH_REC) return 1;
    return catch_state() == CATCH_TAKE && !catch_saving() && !catch_take_kept();
}

/* the D-pad does what it does on side 2 */
static int listening_fx(int st) { return listen == LISTEN_FX && catch_through() && (st == CATCH_READY || st == CATCH_REC); }

static void catch_press(int b, double now)
{
    int st = catch_state();
    static double over_armed = -1;     /* X once on a take that isn't saved: X again clears it */
    if (b != B_X) over_armed = -1;
    if (catch_print_state() != PRINT_IDLE) {
        /* any button calls it off, except the D-pad (the left stick is one too, and
         * it's easily bumped while warping) and a double tap on START */
        if (b == B_UP || b == B_DOWN || b == B_LEFT || b == B_RIGHT) return;
        if (b == B_START && now - print_t < 0.8) return;
        aud_print_cancel();
        return;
    }
    switch (b) {
    case B_A:
        if (st == CATCH_READY) catch_record();
        else if (st == CATCH_REC) catch_stop();
        else if (st == CATCH_TAKE) {
            if (catch_through() && !catch_playing()) aud_play(aud_patch);
            else catch_play_toggle();
        }
        break;
    case B_X:
        if (st != CATCH_TAKE) break;
        if (catch_saving()) { over_armed = -1; say("STILL SAVING..."); break; }
        if (!catch_take_kept() && (over_armed < 0 || now - over_armed > 4.0)) {
            over_armed = now;
            say(catch_through() ? "DRY NOT SAVED! X AGAIN TO LOSE IT" : "NOT SAVED! X AGAIN TO LOSE IT");
            break;
        }
        over_armed = -1;
        rep_btn = -1;
        toast_t = 0;
        if (catch_through()) aud_off();   /* back to side 1; the rack keeps its surprise */
        else aud_quiet();
        catch_listen(0);
        catch_clear();                 /* A records the next one */
        if (listen) listen_to(listen); /* back to hearing the world as you were */
        break;
    case B_START: {
        if (catch_through()) { aud_print(now); break; }
        int r = catch_save();
        if (r == 0) say(st == CATCH_REC ? "STOP FIRST (A), THEN SAVE" : "RECORD SOMETHING FIRST");
        else if (r == 2) say("ALREADY SAVED");
        else if (r < 0) say("STILL SAVING...");
        else say("SAVING...");
        break; }
    case B_LEFT: case B_RIGHT:
        if (st != CATCH_TAKE && !listening_fx(st)) break;
        if (catch_through()) {         /* side 2, or listening through effects: the previous / next patch */
            aud_step(b == B_LEFT ? -1 : 1);
            start_repeat(b, now);
            break;
        }
        /* side 1: slide the chosen marker; held, it speeds up */
        if (!catch_trim_move(b == B_LEFT ? -1 : 1, 0)) { if (catch_saving()) say("STILL SAVING..."); break; }
        start_repeat(b, now);
        break;
    case B_UP: case B_DOWN:            /* side 1: choose the IN or OUT marker; side 2: a surprise / the one before */
        if (st != CATCH_TAKE && !listening_fx(st)) break;
        rep_btn = -1;
        if (!catch_through()) catch_trim_select(!catch_trim_sel());
        else if (b == B_UP) aud_surprise();
        else aud_surprise_back();
        break;
    case B_Y: {                        /* flip the tape: side 1 is dry, side 2 goes through the effects */
        if (st == CATCH_READY || st == CATCH_REC) { listen_next(); break; }
        if (st != CATCH_TAKE) break;
        int was_playing = catch_playing();
        rep_btn = -1;                  /* a held arrow does something else over there */
        toast_t = 0;
        if (!catch_through()) { aud_start(); break; }
        aud_off();
        if (was_playing) catch_play_start();   /* keeps going, dry: an easy before / after */
        break; }
    case B_L2: case B_R2: {            /* the mic's gain; with a take, tape speed, on both sides */
        if (st == CATCH_READY || st == CATCH_REC) {
            if (!catch_gain_step(b == B_L2 ? -1 : 1)) say(b == B_L2 ? "THE MIC AS IT IS" : "THAT'S THE MOST GAIN");
            else if (catch_gain_db() == 0) say("THE MIC AS IT IS");
            else say("GAIN +%d DB", catch_gain_db());
            break;
        }
        if (st != CATCH_TAKE) break;
        static const char *HOW[CATCH_SPEEDS] = { "TWO OCTAVES DOWN", "AN OCTAVE AND A FIFTH DOWN", "AN OCTAVE DOWN", "A FIFTH DOWN",
                                                 "A FOURTH DOWN", "NORMAL SPEED", "A FIFTH UP", "AN OCTAVE UP" };
        if (!catch_speed_step(b == B_L2 ? -1 : 1)) { say(b == B_L2 ? "THAT'S THE SLOWEST" : "THAT'S THE FASTEST"); break; }
        if (catch_speed() == CATCH_NORMAL) say("NORMAL SPEED");
        else say("%s: %s", catch_speed_label(), HOW[catch_speed()]);
        break; }
    case B_L1:                         /* the mic's low cut; with a take, turn the tape round */
        if (st == CATCH_READY || st == CATCH_REC) {
            catch_cut_next();
            say(catch_cut() == CUT_RUMBLE ? "RUMBLE CUT: NO THUMPS" : catch_cut() == CUT_WIND ? "WIND CUT: NO DEEP WIND" : "LOW CUT OFF");
            break;
        }
        if (st != CATCH_TAKE) break;
        catch_flip_direction();
        say(catch_backwards() ? "BACKWARDS" : "FORWARDS");
        break;
    case B_B: case B_R1: leave_catch(M_CHAIN); break;   /* R1: the tab to the right, the rack */
    }
}

/* ---------- buttons ---------- */

static void start_repeat(int b, double now) { rep_btn = b; rep_count = 0; rep_next = now + 0.38; }

static void press(int b)
{
    if (b < 0 || b >= B_COUNT || held[b]) return;
    held[b] = 1;
    double now = clock_now();
    last_input_t = now;
    if (poweroff_ask) {   /* Pi: answering "POWER OFF?" - A says yes, anything else cancels */
        poweroff_ask = 0;
        if (b == B_A) { say("POWERING OFF"); exit_code = 10; running = 0; }
        else toast_t = 0;
        select_used = 1;
        return;
    }
    if (held[B_SELECT] && held[B_START]) {
        if (!platform_is_pi()) {
            static double asked = -10;
            if (b != B_SELECT && b != B_START) return;
            if (take_at_risk() && now - asked > 4.0) {
                asked = now;
                select_used = 1;
                help_on = 0;
                say(mode == M_CATCH ? "NOT SAVED! SELECT + START AGAIN QUITS" : "CATCH'S TAKE ISN'T SAVED! SELECT + START AGAIN QUITS");
                toast_t = 4.f;
                return;
            }
            running = 0;
            return;
        }
        poweroff_ask = 1;
        select_used = 1;
        say("POWER OFF?   A = YES   B = NO");
        toast_t = 1e6f;
        return;
    }
    if (b == B_MENU) { brightness = (brightness + 1) % 5; say("BRIGHTNESS %d", brightness); mark_dirty(); return; }
    if (mode == M_CATCH) {   /* CATCH has its own buttons; Select is only its guide */
        if (b == B_SELECT) { select_down_t = now; select_used = 0; }
        else if (held[B_SELECT]) { select_used = 1; help_on = 0; }
        else catch_press(b, now);
        return;
    }
    if (mode == M_VIEW && view_auto) { mode = M_CHAIN; view_auto = 0; return; }   /* VISUAL came on by itself: any button goes back */
    if (b == B_SELECT) { select_down_t = now; select_used = 0; return; }

    if (held[B_SELECT]) {   /* Select combos work everywhere */
        select_used = 1;
        help_on = 0;
        switch (b) {
        case B_Y:
            if (mode == M_PATCHES) {   /* in the patch list, Select + Y renames */
                if (patch_get(patch_sel)->used) open_naming(NAME_RENAME, patch_sel);
                else say("NOTHING SAVED THERE TO RENAME");
            } else next_output();
            break;
        case B_L1: step_patch(-1); break;
        case B_R1: step_patch(1); break;
        case B_X: open_memory(); break;
        case B_A:
            if (now < save_confirm_until) { save_patch(cur_patch); save_confirm_until = 0; }
            else { save_confirm_until = now + 2.5; say("SELECT + A AGAIN REPLACES %02d %s", cur_patch + 1, patch_get(cur_patch)->name); }
            break;
        case B_B:
            if (mode == M_PATCHES) { bring_back(patch_sel); break; }
            input_mode = (input_mode + 1) % INPUT_MODES;
            engine_set_input_mode(input_mode);
            say("INPUT: %s", INPUT_MODE_NAMES[input_mode]);
            mark_dirty();
            break;
        case B_UP: case B_DOWN:
            brightness += b == B_UP ? 1 : -1;
            brightness = brightness < 0 ? 0 : brightness > 4 ? 4 : brightness;
            say("BRIGHTNESS %d", brightness);
            mark_dirty();
            break;
        }
        return;
    }

    if (mode == M_NAME) { naming_press(b); return; }

    /* everywhere: mute and input trim */
    if (b == B_START) { engine_set_mute(!engine_muted()); if (!engine_muted()) say("SOUND ON"); else toast_t = 0; return; }
    if (b == B_L2 || b == B_R2) { nudge_trim(b == B_L2 ? -1 : 1); start_repeat(b, now); return; }

    const FxDef *d = sel_fx();
    switch (mode) {
    case M_CHAIN:
        switch (b) {
        case B_LEFT:  sel_slot = (sel_slot + NSLOTS - 1) % NSLOTS; break;
        case B_RIGHT: sel_slot = (sel_slot + 1) % NSLOTS; break;
        case B_A:     if (d) { mode = M_MENU; menu_sel = MENU_SETTINGS; remove_confirm = 0; } else open_picker(); break;
        case B_B:     toggle_slot(); break;
        case B_X:     slot_action(now); break;
        case B_DOWN:  if (d) mode = M_SETTINGS; break;
        case B_R1:    open_view(now, 0); break;   /* the tabs: CATCH  RACK  VISUAL */
        case B_L1:    enter_catch(); break;
        }
        break;

    case M_VIEW:
        switch (b) {
        case B_LEFT: case B_RIGHT:
            view_style = (view_style + (b == B_LEFT ? VIEW_STYLES - 1 : 1)) % VIEW_STYLES;
            if (!view_bar_pinned) view_bar_until = now + 3.0;
            mark_dirty();
            break;
        case B_UP: case B_DOWN:
            view_palette = (view_palette + (b == B_UP ? VIEW_PALETTES - 1 : 1)) % VIEW_PALETTES;
            if (!view_bar_pinned) view_bar_until = now + 3.0;
            mark_dirty();
            break;
        case B_A:
            view_bar_pinned = !view_bar_pinned && now >= view_bar_until;
            view_bar_until = 0;
            break;
        case B_Y:
            view_drift = !view_drift;
            drift_next = now + 180.0;
            say(view_drift ? "DRIFT ON: A NEW LOOK EVERY FEW MINUTES" : "DRIFT OFF");
            mark_dirty();
            break;
        case B_L1: case B_B: mode = M_CHAIN; break;
        }
        break;

    case M_MENU:
        switch (b) {
        case B_UP:   menu_sel = (menu_sel + MENU_COUNT - 1) % MENU_COUNT; remove_confirm = 0; break;
        case B_DOWN: menu_sel = (menu_sel + 1) % MENU_COUNT; remove_confirm = 0; break;
        case B_A:    menu_do(); break;
        case B_B:    mode = M_CHAIN; remove_confirm = 0; break;
        }
        break;

    case M_SETTINGS:
        if (!d) { mode = M_CHAIN; break; }
        switch (b) {
        case B_UP:   sel_param_of[sel_slot] = (sel_param() + d->nparams - 1) % d->nparams; break;
        case B_DOWN: sel_param_of[sel_slot] = (sel_param() + 1) % d->nparams; break;
        case B_LEFT: case B_RIGHT: case B_L1: case B_R1:
            adjust(b == B_LEFT || b == B_L1 ? -1 : 1, 0);
            start_repeat(b, now);
            break;
        case B_Y: {
            const ParamDef *p = &d->p[sel_param()];
            engine_set_knob(sel_slot, sel_param(), fx_param_default_knob(p));
            say("%s RESET", p->name);
            mark_dirty();
            break; }
        case B_X: slot_action(now); break;
        case B_A: toggle_slot(); break;
        case B_B: mode = M_CHAIN; break;
        }
        break;

    case M_MOVE:
        switch (b) {
        case B_LEFT:  carry(-1); break;
        case B_RIGHT: carry(1); break;
        case B_A:     mode = M_CHAIN; if (sel_slot != move_from) say("MOVED TO SLOT %d", sel_slot + 1); break;
        case B_B:     while (sel_slot != move_from) carry(sel_slot < move_from ? 1 : -1); mode = M_CHAIN; break;
        }
        break;

    case M_PICKER: {
        int n = picker_count();
        switch (b) {
        /* the modules sit side by side: left / right walks along them, up / down changes the kind */
        /* the tabs run FAVS, then the seven kinds */
        case B_UP: case B_DOWN:
            if (stock) {   /* Brick Pro: up / down jump a screenful; L1 / R1 change the kind */
                pick_item += b == B_DOWN ? 6 : -6;
                if (pick_item < 0) pick_item = 0;
                if (pick_item > n - 1) pick_item = n > 0 ? n - 1 : 0;
                break;
            }
            /* fall through */
        case B_L1: case B_R1:
            if (b == B_UP || b == B_L1) pick_cat = (pick_cat + 1 + CAT_COUNT) % (CAT_COUNT + 1) - 1;
            else pick_cat = (pick_cat + 2) % (CAT_COUNT + 1) - 1;
            pick_item = 0;
            break;
        case B_Y:
            if (pick_item < n) {
                const FxDef *list[32];
                fx_in_category(pick_cat, list, 32);
                int on = fx_toggle_fav(list[pick_item]);
                say(on ? "%s ADDED TO FAVS" : "%s TAKEN OUT OF FAVS", list[pick_item]->name);
                if (pick_cat == CAT_FAVS && pick_item >= picker_count() && pick_item > 0) pick_item--;
                mark_dirty();
            }
            break;
        case B_LEFT:  if (pick_item > 0) pick_item--; if (stock) start_repeat(b, now); break;   /* the list stops at its ends */
        case B_RIGHT: if (pick_item < n - 1) pick_item++; if (stock) start_repeat(b, now); break;
        case B_A:     picker_choose(); break;
        case B_B:     mode = M_CHAIN; break;
        }
        break; }

    case M_PATCHES:
        switch (b) {
        case B_UP:   patch_sel = (patch_sel + NPATCHES - 1) % NPATCHES; start_repeat(b, now); break;
        case B_DOWN: patch_sel = (patch_sel + 1) % NPATCHES; start_repeat(b, now); break;
        case B_L1: case B_LEFT:  patch_sel = patch_sel >= 10 ? patch_sel - 10 : 0; break;
        case B_R1: case B_RIGHT: patch_sel = patch_sel + 10 < NPATCHES ? patch_sel + 10 : NPATCHES - 1; break;
        case B_A:
            if (patch_get(patch_sel)->used) { load_patch(patch_sel); mode = M_CHAIN; }
            else say("NOTHING SAVED THERE YET");
            break;
        case B_Y:
            if (patch_get(patch_sel)->used && (over_slot != patch_sel || now > over_until)) {   /* there's a patch there: ask first */
                over_slot = patch_sel;
                over_until = now + 4.0;
                say("Y AGAIN REPLACES %02d %s", patch_sel + 1, patch_get(patch_sel)->name);
                toast_t = 4.f;
                break;
            }
            over_slot = -1;
            open_naming(NAME_SAVE, patch_sel);
            break;
        case B_X:
            surprise();
            if (patch_get(patch_sel)->used) open_memory();   /* on to an empty slot, so Y saves it there */
            break;
        case B_B: mode = M_CHAIN; break;
        }
        break;
    }
}

static void release(int b)
{
    if (b < 0 || b >= B_COUNT || !held[b]) return;
    held[b] = 0;
    if (b == rep_btn) rep_btn = -1;
    if (b == B_SELECT) { select_down_t = -1; help_on = 0; }
}

static void repeat_tick(double now)
{
    if (rep_btn < 0 || !held[rep_btn] || now < rep_next) return;
    rep_count++;
    rep_next = now + (rep_count < 8 ? 0.08 : 0.04);
    switch (rep_btn) {
    case B_LEFT: case B_RIGHT: case B_L1: case B_R1:
        if (mode == M_SETTINGS) adjust(rep_btn == B_LEFT || rep_btn == B_L1 ? -1 : 1, rep_count);
        else if (mode == M_PICKER && (rep_btn == B_LEFT || rep_btn == B_RIGHT)) {
            int n = picker_count();
            if (rep_btn == B_LEFT && pick_item > 0) pick_item--;
            if (rep_btn == B_RIGHT && pick_item < n - 1) pick_item++;
            rep_next = now + (rep_count < 4 ? 0.12 : 0.06);
        } else if (mode == M_CATCH && (rep_btn == B_LEFT || rep_btn == B_RIGHT)) {
            if ((catch_state() != CATCH_TAKE && !listening_fx(catch_state())) || catch_print_state() != PRINT_IDLE) { rep_btn = -1; break; }
            if (catch_through()) {     /* side 2: through the patches, slowly enough to hear each one start */
                aud_step(rep_btn == B_LEFT ? -1 : 1);
                rep_next = now + 0.45;
            } else {
                catch_trim_move(rep_btn == B_LEFT ? -1 : 1, rep_count);
                rep_next = now + 0.04;
            }
        }
        break;
    case B_L2: case B_R2:
        if (!held[B_SELECT]) nudge_trim(rep_btn == B_L2 ? -1 : 1);
        rep_next = now + 0.12;
        break;
    case B_UP:   if (mode == M_PATCHES) patch_sel = (patch_sel + NPATCHES - 1) % NPATCHES; break;
    case B_DOWN: if (mode == M_PATCHES) patch_sel = (patch_sel + 1) % NPATCHES; break;
    }
}

static int swap_label(int b)
{
    if (!nintendo_labels) return b;
    switch (b) { case B_A: return B_B; case B_B: return B_A; case B_X: return B_Y; case B_Y: return B_X; }
    return b;
}

static int key_to_btn(SDL_Keycode k)
{
    switch (k) {
    case SDLK_UP: return B_UP;   case SDLK_DOWN: return B_DOWN;
    case SDLK_LEFT: return B_LEFT; case SDLK_RIGHT: return B_RIGHT;
    case SDLK_z: return B_A; case SDLK_x: return B_B; case SDLK_a: return B_X; case SDLK_s: return B_Y;
    case SDLK_q: return B_L1; case SDLK_w: return B_R1; case SDLK_1: return B_L2; case SDLK_2: return B_R2;
    case SDLK_RETURN: return B_START; case SDLK_BACKSPACE: return B_SELECT; case SDLK_m: return B_MENU;
    case SDLK_ESCAPE: running = 0; return -1;
    }
    return -1;
}

static int cbutton_to_btn(int cb)
{
    switch (cb) {
    case SDL_CONTROLLER_BUTTON_DPAD_UP: return B_UP;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return B_DOWN;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return B_LEFT;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return B_RIGHT;
    case SDL_CONTROLLER_BUTTON_A: return swap_label(B_A);
    case SDL_CONTROLLER_BUTTON_B: return swap_label(B_B);
    case SDL_CONTROLLER_BUTTON_X: return swap_label(B_X);
    case SDL_CONTROLLER_BUTTON_Y: return swap_label(B_Y);
    case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return B_L1;
    case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return B_R1;
    case SDL_CONTROLLER_BUTTON_START: return B_START;
    case SDL_CONTROLLER_BUTTON_BACK: return B_SELECT;
    case SDL_CONTROLLER_BUTTON_GUIDE: return B_MENU;
    }
    return -1;
}

static void trigger(int b, int value)
{
    if (value > 16000 && !held[b]) press(b);
    else if (value < 8000 && held[b]) release(b);
}

/* ---------- the sticks ---------- */

static float deadzone(float v)
{
    const float dz = 0.18f;
    float a = fabsf(v);
    if (a < dz) return 0.f;
    float o = (a - dz) / (1.f - dz);
    return copysignf(o > 1.f ? 1.f : o, v);
}

/* Left stick: the strongest direction past 60% holds that D-pad button
 * (so hold-to-repeat works the same); it lets go below 35%. */
static void left_stick_tick(void)
{
    float ax = fabsf(stick_lx), ay = fabsf(stick_ly);
    int cand = -1;
    if (ax > 0.6f || ay > 0.6f) cand = ax > ay ? (stick_lx < 0 ? B_LEFT : B_RIGHT) : (stick_ly < 0 ? B_UP : B_DOWN);
    int want = cand;
    if (stick_dir >= 0 && cand < 0) {
        float v = stick_dir == B_LEFT || stick_dir == B_RIGHT ? ax : ay;
        int same_side = stick_dir == B_LEFT ? stick_lx < 0 : stick_dir == B_RIGHT ? stick_lx > 0 :
                        stick_dir == B_UP ? stick_ly < 0 : stick_ly > 0;
        if (v > 0.35f && same_side) want = stick_dir;
    }
    if (want == stick_dir) return;
    if (stick_dir >= 0) release(stick_dir);
    stick_dir = want;
    if (want >= 0) press(want);
}

static void warp_click(void);
static void warp_next_mode(void)
{
    int m = (warp_mode() + 1) % WARP_MODES;
    warp_set_mode(m);
    warp_held = 0;
    static const char *HOW[WARP_MODES] = {
        "TAPE: SLOW / FAST, DARK / WASH", "FILTER: LOW / HIGH, UP = RESONANCE", "STUTTER: LONG / TINY, UP CHOPS, DOWN DROPS",
        "DUB: ECHO TIME, UP = MORE REPEATS", "SCRUB: FREEZE AND SLIDE BACK, UP = SPRAY", "PITCH: -12 / +12, UP = SHIMMER" };
    say("%s", HOW[m]);
    toast_t = 3.f;
    mark_dirty();
}

/* the right stick's click (and the left's, which is easier while warping) */
static void stick_click(int left, int down, double now)
{
    if (left) {
        if (down) { l3_down = 1; l3_t = now; return; }
        int was = l3_down;
        l3_down = 0;
        if (was == 2) return;
        if (gest_rec) {   /* finished recording a gesture */
            gest_rec = 0;
            if (gest_n > 6) { gest_play = 1; gest_i = 0; say("GESTURE LOOPING - CLICK A STICK TO STOP"); }
            return;
        }
    } else if (!down) return;
    if (held[B_SELECT]) { select_used = 1; warp_next_mode(); return; }
    if (gest_play) { gest_play = 0; say("GESTURE STOPPED"); return; }
    warp_click();
}

/* Right stick: WARP. Clicking it holds the warp where it is. */
static void warp_click(void)
{
    last_input_t = clock_now();
    sticks_seen = 1;
    if (warp_held) { warp_held = 0; say("WARP LET GO"); }
    else if (fabsf(warp_x) > 0.05f || fabsf(warp_y) > 0.05f) { warp_held = 1; say("WARP HELD - CLICK A STICK AGAIN TO LET GO"); }
    else say("WARP: PUSH THE RIGHT STICK. CLICK A STICK TO HOLD");
}

static float warp_tick(double now)
{
    float wx = deadzone(stick_rx), wy = -deadzone(stick_ry);   /* up = wash, down = dark */
    /* hold the left stick click a moment: record the right stick's movement */
    if (l3_down == 1 && !gest_rec && !held[B_SELECT] && now - l3_t > 0.35) { gest_rec = 1; gest_n = 0; gest_play = 0; warp_held = 0; say("RECORDING A GESTURE - MOVE THE RIGHT STICK"); }
    if (gest_rec) {
        gest_x[gest_n] = wx; gest_y[gest_n] = wy;
        if (++gest_n == GEST_MAX) { gest_rec = 0; gest_play = 1; gest_i = 0; l3_down = 2; say("THAT'S THE LONGEST GESTURE - LOOPING IT"); }
    }
    if (gest_play && gest_n > 0) { wx = gest_x[gest_i]; wy = gest_y[gest_i]; gest_i = (gest_i + 1) % gest_n; }
    if (fabsf(stick_rx) > 0.3f || fabsf(stick_ry) > 0.3f || fabsf(stick_lx) > 0.3f || fabsf(stick_ly) > 0.3f) sticks_seen = 1;
    if (fabsf(wx) > 0.01f || fabsf(wy) > 0.01f) last_input_t = now;
    if (!warp_held || gest_play) { warp_x = wx; warp_y = wy; }
    warp_set(warp_x, warp_y);
    if (warp_held || gest_play || gest_rec || fabsf(warp_x) > 0.02f || fabsf(warp_y) > 0.02f || warp_busy()) warp_seen_t = now;
    if (mode == M_CATCH && !catch_through()) return 0.f;   /* the dry side goes around WARP, so its pad stays away */
    double age = now - warp_seen_t;
    return age < 0.4 ? 1.f : age < 0.9 ? (float)((0.9 - age) / 0.5) : 0.f;
}

/* ---------- a pad SDL doesn't know: pad.cfg ---------- */

static void load_pad(void)
{
    FILE *f = fopen("pad.cfg", "r");
    if (!f) return;
    char line[128];
    int n = 0;
    while (fgets(line, sizeof(line), f)) {
        char name[16], type[8];
        int idx, val, base = 0;
        if (line[0] == '#' || sscanf(line, "%15s %7s %d %d %d", name, type, &idx, &val, &base) < 4) continue;
        for (int p = 0; p < P_COUNT; p++) {
            if (strcmp(name, PNAME[p])) continue;
            pmap[p].type = !strcmp(type, "btn") ? SRC_BTN : !strcmp(type, "hat") ? SRC_HAT : !strcmp(type, "axis") ? SRC_AXIS : SRC_NONE;
            pmap[p].idx = idx; pmap[p].val = val; pmap[p].base = base;
            n++;
        }
    }
    fclose(f);
    pad_learned = n > 0;
    nlog("pad.cfg: %d controls", n);
}

static void save_pad(void)
{
    FILE *f = fopen("pad.cfg.tmp", "w");
    if (!f) return;
    fprintf(f, "# SKIFF's button setup for this pad. Delete this file (or use SKIFF BUTTONS) to set it up again.\n");
    static const char *T[] = { "none", "btn", "hat", "axis" };
    for (int p = 0; p < P_COUNT; p++)
        if (pmap[p].type != SRC_NONE) fprintf(f, "%s %s %d %d %d\n", PNAME[p], T[pmap[p].type], pmap[p].idx, pmap[p].val, pmap[p].base);
    fclose(f);
    rename("pad.cfg.tmp", "pad.cfg");
}

/* events from a pad set up in pad.cfg */
static void pad_raw_event(const SDL_Event *e)
{
    for (int p = 0; p < P_COUNT; p++) {
        const Src *m = &pmap[p];
        if (e->type == SDL_JOYBUTTONDOWN || e->type == SDL_JOYBUTTONUP) {
            if (m->type != SRC_BTN || m->idx != e->jbutton.button) continue;
            int down = e->type == SDL_JOYBUTTONDOWN;
            if (p == P_R3 || p == P_L3) stick_click(p == P_L3, down, clock_now());
            else if (p < B_COUNT) { if (down) press(p); else release(p); }
        } else if (e->type == SDL_JOYHATMOTION) {
            if (m->type != SRC_HAT || m->idx != e->jhat.hat || p >= B_COUNT) continue;
            int on = (e->jhat.value & m->val) != 0;
            if (on && !held[p]) press(p);
            else if (!on && held[p]) release(p);
        } else if (e->type == SDL_JOYAXISMOTION) {
            if (m->type != SRC_AXIS || m->idx != e->jaxis.axis) continue;
            float v = (float)(e->jaxis.value - m->base) * (float)m->val / 32767.f;
            if (v > 1.f) v = 1.f;
            if (v < -1.f) v = -1.f;
            if (p == P_LX) stick_lx = v;
            else if (p == P_LY) stick_ly = v;
            else if (p == P_RX) stick_rx = v;
            else if (p == P_RY) stick_ry = v;
            else if (p < B_COUNT) {
                if (v > 0.5f && !held[p]) press(p);
                else if (v < 0.25f && held[p]) release(p);
            }
        }
    }
}

static void present(void);
static uint32_t *g_fb;

/* The button setup: one prompt at a time, for a pad SDL doesn't know.
 * Returns 1 when done (pad.cfg written), 0 if it was left. */
static int learn_pad(SDL_Joystick *joy)
{
    enum { K_ANY, K_BTN, K_AXIS };
    static const struct { int p; const char *prompt; int optional, kind; } ST[] = {
        { B_UP, "PRESS UP", 0, K_ANY }, { B_DOWN, "PRESS DOWN", 0, K_ANY },
        { B_LEFT, "PRESS LEFT", 0, K_ANY }, { B_RIGHT, "PRESS RIGHT", 0, K_ANY },
        { B_A, "PRESS A", 0, K_ANY }, { B_B, "PRESS B", 0, K_ANY }, { B_X, "PRESS X", 0, K_ANY }, { B_Y, "PRESS Y", 0, K_ANY },
        { B_L1, "PRESS L1", 0, K_ANY }, { B_R1, "PRESS R1", 0, K_ANY },
        { B_L2, "PRESS L2", 1, K_ANY }, { B_R2, "PRESS R2", 1, K_ANY },
        { B_SELECT, "PRESS SELECT", 0, K_ANY }, { B_START, "PRESS START", 0, K_ANY }, { B_MENU, "PRESS MENU", 1, K_BTN },
        { P_LX, "LEFT STICK: PUSH RIGHT", 1, K_AXIS }, { P_LY, "LEFT STICK: PUSH DOWN", 1, K_AXIS },
        { P_RX, "RIGHT STICK: PUSH RIGHT", 1, K_AXIS }, { P_RY, "RIGHT STICK: PUSH DOWN", 1, K_AXIS },
        { P_R3, "CLICK THE RIGHT STICK", 1, K_BTN },
        { P_L3, "CLICK THE LEFT STICK", 1, K_BTN },
    };
    const int total = (int)(sizeof(ST) / sizeof(ST[0]));
    int nax = SDL_JoystickNumAxes(joy);
    if (nax > 16) nax = 16;
    int base[16] = { 0 };
    SDL_JoystickUpdate();
    for (int i = 0; i < nax; i++) {
        Sint16 v0;
        base[i] = SDL_JoystickGetAxisInitialState(joy, i, &v0) ? v0 : SDL_JoystickGetAxis(joy, i);
    }
    nlog("button setup: %s, %d buttons, %d hats, %d axes", SDL_JoystickName(joy), SDL_JoystickNumButtons(joy), SDL_JoystickNumHats(joy), nax);
    Src got[P_COUNT];
    memset(got, 0, sizeof(got));
    for (int k = 0; k < total; k++) {
        double t0 = clock_now(), note_until = 0;
        Src cand = { SRC_NONE, 0, 0, 0 };
        int captured = 0;
        while (running) {
            SDL_Event e;
            while (SDL_PollEvent(&e)) {
                if (e.type == SDL_QUIT || (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE)) return 0;
                if (captured) {   /* wait for it to come back to rest */
                    if ((cand.type == SRC_BTN && e.type == SDL_JOYBUTTONUP && e.jbutton.button == cand.idx) ||
                        (cand.type == SRC_HAT && e.type == SDL_JOYHATMOTION && e.jhat.hat == cand.idx && !(e.jhat.value & cand.val)) ||
                        (cand.type == SRC_AXIS && e.type == SDL_JOYAXISMOTION && e.jaxis.axis == cand.idx &&
                         abs(e.jaxis.value - cand.base) < 8000))
                        captured = 2;
                    continue;
                }
                Src c = { SRC_NONE, 0, 0, 0 };
                if (e.type == SDL_JOYBUTTONDOWN && ST[k].kind != K_AXIS) { c.type = SRC_BTN; c.idx = e.jbutton.button; }
                else if (e.type == SDL_JOYHATMOTION && ST[k].kind == K_ANY) {
                    int v = e.jhat.value;
                    if (v && !(v & (v - 1))) { c.type = SRC_HAT; c.idx = e.jhat.hat; c.val = v; }
                } else if (e.type == SDL_JOYAXISMOTION && ST[k].kind != K_BTN && e.jaxis.axis < nax) {
                    int d = e.jaxis.value - base[e.jaxis.axis];
                    if (abs(d) > 20000) { c.type = SRC_AXIS; c.idx = e.jaxis.axis; c.val = d > 0 ? 1 : -1; c.base = base[e.jaxis.axis]; }
                }
                if (c.type == SRC_NONE) continue;
                int taken = 0;
                for (int j = 0; j < P_COUNT; j++) {
                    if (got[j].type != c.type || got[j].idx != c.idx) continue;
                    if (c.type == SRC_AXIS && j < B_COUNT && ST[k].p < B_COUNT && got[j].val != c.val) continue;   /* the other half of an axis */
                    if (c.type == SRC_HAT && got[j].val != c.val) continue;
                    taken = 1;
                }
                if (taken) { note_until = clock_now() + 1.2; continue; }
                cand = c;
                captured = 1;
                got[ST[k].p] = c;
                nlog("  %s = %d %d %d %d", PNAME[ST[k].p], c.type, c.idx, c.val, c.base);
            }
            double el = clock_now() - t0;
            if (captured == 2) break;
            if (!captured && ST[k].optional && el > 7.0) { nlog("  %s skipped", PNAME[ST[k].p]); break; }
            int skip_in = !captured && ST[k].optional ? (int)ceil(7.0 - el) : 0;
            screen_learn(g_fb, ST[k].prompt, k + 1, total, skip_in,
                         clock_now() < note_until ? "THAT ONE'S ALREADY SET - TRY THE NEXT ONE" : captured ? "GOT IT - NOW LET GO" : "");
            present();
            SDL_Delay(33);
        }
        if (!running) return 0;
    }
    memcpy(pmap, got, sizeof(pmap));
    pad_learned = 1;
    save_pad();
    return 1;
}

/* ---------- loading screen ---------- */

static SDL_Renderer *g_ren;
static SDL_Texture *g_tex;
static uint32_t *g_fb;
static double splash_t0;
static int splash_skip;

/* Show the 512x384 picture as large as the screen allows, kept 4:3.
 * Whole-number sizes (the Brick: exactly 2x) are drawn pixel for pixel.
 * Anything else (a 1080p monitor: 2.8x) would make some pixels wider than
 * others and the small text uneven, so the picture is first blown up by a
 * whole number with hard edges, then eased down to fit: crisp and even. */
static void show_frame(SDL_Renderer *ren, SDL_Texture *tex)
{
    static SDL_Texture *big;
    static int big_k;
    int w, h; SDL_GetRendererOutputSize(ren, &w, &h);
    SDL_Rect dst;
    if (w * 3 > h * 4) { dst.h = h; dst.w = h * 4 / 3; } else { dst.w = w; dst.h = w * 3 / 4; }
    dst.x = (w - dst.w) / 2; dst.y = (h - dst.h) / 2;
    SDL_Texture *src = tex;
    if (dst.w % SCR_W != 0 && SDL_RenderTargetSupported(ren)) {
        int k = (dst.w + SCR_W - 1) / SCR_W;
        if (k < 2) k = 2;
        if (big && big_k != k) { SDL_DestroyTexture(big); big = NULL; }
        if (!big) {
            big = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_TARGET, SCR_W * k, SCR_H * k);
            if (big) { SDL_SetTextureScaleMode(big, SDL_ScaleModeLinear); big_k = k; nlog("screen %dx%d: drawn at %dx then eased to %dx%d", w, h, k, dst.w, dst.h); }
        }
        if (big && SDL_SetRenderTarget(ren, big) == 0) {
            SDL_RenderCopy(ren, tex, NULL, NULL);
            SDL_SetRenderTarget(ren, NULL);
            src = big;
        }
    }
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);
    SDL_RenderCopy(ren, src, NULL, &dst);
    SDL_RenderPresent(ren);
}

static void present(void)
{
    SDL_UpdateTexture(g_tex, NULL, g_fb, SCR_W * 4);
    show_frame(g_ren, g_tex);
}

/* one frame of the loading screen; any button skips the wait at the end */
static void splash_frame(const char *status)
{
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT) running = 0;
        if (e.type == SDL_KEYDOWN || e.type == SDL_CONTROLLERBUTTONDOWN || e.type == SDL_JOYBUTTONDOWN) splash_skip = 1;
    }
    screen_splash(g_fb, clock_now() - splash_t0, status, brightness);
    present();
}

/* ---------- main ---------- */

int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);
    setvbuf(stdout, NULL, _IOLBF, 0);
    nlog_open("skiff-log.txt");
    nlog("SKIFF %s", VERSION);

    load_config();
    if (strcmp(audio_driver, "auto") != 0) setenv("SDL_AUDIODRIVER", audio_driver, 1);
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_JOYSTICK) != 0) {
        nlog("SDL_Init failed: %s", SDL_GetError());
        return 1;
    }
    perf0 = SDL_GetPerformanceCounter();
    SDL_GameControllerAddMappingsFromFile("gamecontrollerdb.txt");

    SDL_Window *win = SDL_CreateWindow("SKIFF", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                                       1024, 768, SDL_WINDOW_FULLSCREEN_DESKTOP);
    if (!win) win = SDL_CreateWindow("SKIFF", 0, 0, 1024, 768, 0);
    if (!win) { nlog("window failed: %s", SDL_GetError()); return 1; }
    SDL_ShowCursor(SDL_DISABLE);
    SDL_Renderer *ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!ren) ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    if (!ren) { nlog("renderer failed: %s", SDL_GetError()); return 1; }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");   /* crisp pixels */
    SDL_Texture *tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, SCR_W, SCR_H);
    if (tex) SDL_SetTextureScaleMode(tex, SDL_ScaleModeNearest);
    uint32_t *fb = malloc(SCR_W * SCR_H * 4);
    view_init();
    g_ren = ren; g_tex = tex; g_fb = fb;
    screen_init();
    splash_t0 = clock_now();
    splash_frame("POWERING UP");

    SDL_GameController *pad = NULL;
    SDL_Joystick *joy = NULL;
    const char *plat = getenv("SKIFF_PLATFORM");
    stock = plat && !strcmp(plat, "trimui-stock");
    if (getenv("SKIFF_LEARN_PAD")) learn_force = 1;        /* SKIFF BUTTONS: set the buttons up again */
    if (!learn_force) load_pad();
    int use_raw = pad_learned || learn_force;
    nlog("joysticks: %d%s", SDL_NumJoysticks(), use_raw ? " (using the button setup)" : "");
    for (int i = 0; i < SDL_NumJoysticks(); i++) {
        nlog("  %d: %s (mapped: %s)", i, SDL_JoystickNameForIndex(i), SDL_IsGameController(i) ? "yes" : "no");
        if (!pad && !joy) {
            if (!use_raw && SDL_IsGameController(i)) pad = SDL_GameControllerOpen(i);
            else joy = SDL_JoystickOpen(i);
        }
    }

    /* SKIFF MIC TEST: record the built-in mic once, write the report, and stop */
    if (getenv("SKIFF_MICTEST")) {
        int r = mictest_run(fb, present, &running);
        if (pad) SDL_GameControllerClose(pad);
        if (joy) SDL_JoystickClose(joy);
        SDL_Quit();
        nlog_close();
        return r;
    }

    engine_init((float)acfg.rate);
    view_set_rate((float)acfg.rate);
    engine_set_lock(audio_lock, audio_unlock);
    splash_frame("LOADING PATCHES");
    patch_init("patches.txt");
    if (!load_state()) load_patch(cur_patch);
    if (patch_moved(cur_patch) >= 0) cur_patch = patch_moved(cur_patch);   /* it moved up past the presets */
    engine_set_trim(trim_db);
    engine_set_patch_level(patch_level);
    engine_set_input_mode(input_mode);
    splash_frame("LISTENING FOR THE ADAPTER");
    audio_set_volume(adapter_gain());   /* half from the first sound, until the output is known */
    audio_start(&acfg);
    /* let the bobber land: about two seconds in all, or less if a button is pressed */
    while (running && !splash_skip && clock_now() - splash_t0 < 2.2) {
        double f0 = clock_now();
        splash_frame("");
        double spent = clock_now() - f0;
        if (spent < 0.033) SDL_Delay((Uint32)((0.033 - spent) * 1000));
    }
    { SDL_Event e; while (SDL_PollEvent(&e)) if (e.type == SDL_QUIT) running = 0; }   /* the skip press isn't a command */
    /* a pad SDL doesn't know: set its buttons up once (or again, from SKIFF BUTTONS) */
    if (running && joy && !pad && (learn_force || (!pad_learned && stock))) {
        if (learn_pad(joy)) { say("BUTTONS SAVED. HOLD SELECT FOR THE GUIDE"); toast_t = 4.f; }
        SDL_Event e; while (SDL_PollEvent(&e)) if (e.type == SDL_QUIT) running = 0;
    }
    {
        if (patch_moved(cur_patch) >= 0) cur_patch = patch_moved(cur_patch);   /* you were on a patch of yours that moved */
        const Patch *p = patch_get(cur_patch);
        if (scratch) say("NEW %s  (NOT SAVED YET)", scratch_name);
        else say("%02d %s", cur_patch + 1, p && p->used ? p->name : "");
        int first = -1;
        for (int i = 0; i < NPRESETS; i++) if (patch_moved(i) >= 0 && (first < 0 || patch_moved(i) < first)) first = patch_moved(i);
        if (patch_moved_count() > 0) {   /* an upgrade put fresh presets in 1-50 */
            say("NEW PRESETS 1-50. YOURS MOVED TO %02d ON", first + 1);
            toast_t = 6.f;
            nlog("presets upgraded; %d of your patches moved, first to %d", patch_moved_count(), first + 1);
        }
    }

    double last = clock_now();
    if (volume_popup) volmon_start();
    volkeys_open();
    last_input_t = last;
    UiState ui;
    memset(&ui, 0, sizeof(ui));

    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
            case SDL_QUIT: running = 0; break;
            case SDL_KEYDOWN: if (!e.key.repeat) press(key_to_btn(e.key.keysym.sym)); break;
            case SDL_KEYUP: release(key_to_btn(e.key.keysym.sym)); break;
            case SDL_CONTROLLERBUTTONDOWN:
                if (e.cbutton.button == SDL_CONTROLLER_BUTTON_RIGHTSTICK || e.cbutton.button == SDL_CONTROLLER_BUTTON_LEFTSTICK)
                    stick_click(e.cbutton.button == SDL_CONTROLLER_BUTTON_LEFTSTICK, 1, clock_now());
                else press(cbutton_to_btn(e.cbutton.button));
                break;
            case SDL_CONTROLLERBUTTONUP:
                if (e.cbutton.button == SDL_CONTROLLER_BUTTON_LEFTSTICK) stick_click(1, 0, clock_now());
                else release(cbutton_to_btn(e.cbutton.button));
                break;
            case SDL_CONTROLLERAXISMOTION:
                if (e.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT) trigger(B_L2, e.caxis.value);
                if (e.caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) trigger(B_R2, e.caxis.value);
                if (e.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX) stick_lx = e.caxis.value / 32767.f;
                if (e.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY) stick_ly = e.caxis.value / 32767.f;
                if (e.caxis.axis == SDL_CONTROLLER_AXIS_RIGHTX) stick_rx = e.caxis.value / 32767.f;
                if (e.caxis.axis == SDL_CONTROLLER_AXIS_RIGHTY) stick_ry = e.caxis.value / 32767.f;
                break;
            case SDL_JOYBUTTONDOWN:
            case SDL_JOYBUTTONUP:
                if (pad) break;
                if (pad_learned) { pad_raw_event(&e); break; }
                if (e.type == SDL_JOYBUTTONDOWN) nlog("raw button %d down", e.jbutton.button);
                for (int b = 0; b < B_COUNT; b++)
                    if (raw_btn[b] == e.jbutton.button) {
                        if (e.type == SDL_JOYBUTTONDOWN) press(b); else release(b);
                    }
                break;
            case SDL_JOYHATMOTION:
                if (pad) break;
                if (pad_learned) { pad_raw_event(&e); break; }
                {
                    Uint8 v = e.jhat.value;
                    int want[4] = { !!(v & SDL_HAT_UP), !!(v & SDL_HAT_DOWN), !!(v & SDL_HAT_LEFT), !!(v & SDL_HAT_RIGHT) };
                    for (int i = 0; i < 4; i++) {
                        if (want[i] && !held[B_UP + i]) press(B_UP + i);
                        if (!want[i] && held[B_UP + i]) release(B_UP + i);
                    }
                }
                break;
            case SDL_JOYAXISMOTION:
                if (pad) break;
                if (pad_learned) { pad_raw_event(&e); break; }
                if (e.jaxis.axis == raw_l2_axis) trigger(B_L2, e.jaxis.value);
                if (e.jaxis.axis == raw_r2_axis) trigger(B_R2, e.jaxis.value);
                break;
            case SDL_JOYDEVICEADDED:
                if (!pad && !joy && pad_learned) joy = SDL_JoystickOpen(e.jdevice.which);
                break;
            case SDL_CONTROLLERDEVICEADDED:
                if (!pad && !pad_learned) { pad = SDL_GameControllerOpen(e.cdevice.which); if (pad && joy) { SDL_JoystickClose(joy); joy = NULL; } }
                break;
            case SDL_AUDIODEVICEADDED:
            case SDL_AUDIODEVICEREMOVED:
                audio_device_event(e.type == SDL_AUDIODEVICEADDED, e.adevice.iscapture, e.adevice.which);
                break;
            }
        }

        double now = clock_now(), dt = now - last;
        last = now;
        if (toast_t > 0) toast_t -= (float)dt;
        repeat_tick(now);
        left_stick_tick();
        float warp_a = warp_tick(now);
        audio_poll(now);
        if (held[B_SELECT] && !select_used && select_down_t >= 0 && now - select_down_t > 0.6 && mode != M_PICKER && mode != M_PATCHES && mode != M_NAME && !(mode == M_CATCH && catch_print_state() != PRINT_IDLE)) help_on = 1;
        if (now >= battery_next) { battery_read(&battery, &charging); battery_next = now + 15.0; }
        if (platform_is_pi() && now >= health_next) {
            chip_temp = platform_temp_c();
            platform_health(&low_power, &slowed);
            health_next = now + 3.0;
            if (low_power && now - warned_power_t > 120) {
                say("LOW POWER: USE A 3A (15W) CHARGER");
                warned_power_t = now;
                nlog("low power warning, chip %.0fC", chip_temp);
            } else if (slowed && now - warned_heat_t > 120) {
                say("CHIP IS HOT (%.0fC): IT'S SLOWING DOWN", chip_temp);
                warned_heat_t = now;
                nlog("slowed down, chip %.0fC", chip_temp);
            }
        }
        if (state_dirty && now > state_save_at) save_state();
        if (mode == M_CHAIN && view_idle_minutes > 0 && !help_on && now - last_input_t > view_idle_minutes * 60.0) open_view(now, 1);
        view_tick(now);

        SlotSpec spec[NSLOTS];
        engine_get(spec);
        const FxDef *d = sel_fx();
        if (d && sel_param_of[sel_slot] >= d->nparams) sel_param_of[sel_slot] = 0;

        ui.t = now;
        ui.dt = (float)dt;
        ui.sel_slot = sel_slot;
        ui.sel_param = sel_param_of[sel_slot];
        ui.mode = mode;
        ui.menu_sel = menu_sel;
        ui.remove_confirm = remove_confirm;
        ui.patch = cur_patch;
        ui.scratch = scratch;
        ui.patch_name = scratch ? scratch_name : patch_get(cur_patch)->used ? patch_get(cur_patch)->name : "UNSAVED";
        ui.edited = !scratch && !patch_same(patch_get(cur_patch), spec);
        ui.battery = battery;
        ui.charging = charging;
        ui.name_text = name_buf;
        ui.name_title = name_title;
        ui.key_row = key_row;
        ui.key_col = key_col;
        engine_meters(&ui.m);
        audio_status(&ui.a);
        adapter_tick(&ui.a, now);
        ui.vol = ui.a.out_ok && !strcmp(ui.a.out_label, "ADAPTER") && volkeys_found() ? (float)adapter_vol / VOL_STEPS : -1.f;
        {
            static char last_out[80] = "";
            char now_out[80];
            snprintf(now_out, sizeof(now_out), "%s|%s", ui.a.out_label, ui.a.out_name);
            if (last_out[0] && strcmp(now_out, last_out) != 0 && ui.a.out_ok)
                say("OUTPUT: %s (%.24s)%s", ui.a.out_label, ui.a.out_name, ui.a.out_fallback ? " - CHOSEN ONE MISSING" : "");
            if (ui.a.out_ok) snprintf(last_out, sizeof(last_out), "%s", now_out);
        }
        ui.trim_db = trim_db;
        ui.input_mode = input_mode;
        ui.muted = engine_muted();
        ui.brightness = brightness;
        ui.toast = toast;
        ui.toast_a = toast_t > 0.6f ? 1.f : (toast_t > 0 ? toast_t / 0.6f : 0);
        ui.pick_cat = pick_cat; ui.pick_item = pick_item;
        ui.patch_sel = patch_sel;
        ui.help = help_on;
        ui.is_pi = platform_is_pi();
        ui.sticks = sticks_seen || warp_held;
        ui.stock = stock;
        ui.temp_c = chip_temp;
        ui.low_power = low_power;
        ui.slowed = slowed;

        if (mode == M_CATCH) {
            catch_poll(now);
            listen_tick(&ui.a);
            aud_print_tick();
            {
                char sm[160];
                int sv = catch_just_saved(sm, sizeof(sm));
                if (sv > 0) say("SAVED: %s", sm);
                else if (sv < 0) say("COULDN'T SAVE: %s", sm);
            }
            if (catch_just_filled()) say("%d SECONDS IS THE MOST: STOPPED AND KEPT", CATCH_MAX_S);
            CatchUi c;
            memset(&c, 0, sizeof(c));
            static float shown_lv;
            float lv = catch_level();
            shown_lv = lv > shown_lv ? lv : shown_lv * expf(-(float)dt * 6.f);
            c.t = now;
            c.state = catch_state();
            c.level = shown_lv;
            c.rec_s = catch_rec_seconds();
            c.take_s = catch_take_seconds();
            c.play_pos = catch_play_pos();
            c.playing = catch_playing();
            c.mic = catch_has_mic();
            c.peaks = catch_peaks(&c.npeaks);
            static float look[CATCH_LOOK_PEAKS];
            if (c.state == CATCH_READY) { c.peaks = look; c.npeaks = catch_look(look); }
            c.before = catch_before_peaks();
            c.loud_at = catch_loud_marks();
            c.loud = catch_too_loud();
            c.take_loud = catch_take_loud();
            c.listen = listen;
            c.gain_db = catch_gain_db();
            c.cut = catch_cut();
            c.through = catch_through();
            c.saved_dry = catch_take_saved();
            c.saved_fx = catch_print_saved(aud_tag());
            c.print = catch_print_state();
            c.print_pos = catch_print_pos();
            c.print_s = catch_print_seconds();
            c.print_tail = catch_print_tail();
            c.ringing = aud_ringing(now);
            char through_name[48] = "YOUR RACK";
            if (aud_patch >= 0) snprintf(through_name, sizeof(through_name), "%02d %s", aud_patch + 1, patch_get(aud_patch)->name);
            else if (scratch) snprintf(through_name, sizeof(through_name), "%s", scratch_name);
            c.through_name = through_name;
            c.surprise = aud_patch < 0 && scratch;
            if (aud_patch >= 0) snprintf(c.through_short, sizeof(c.through_short), "%02d", aud_patch + 1);
            else snprintf(c.through_short, sizeof(c.through_short), "%s", scratch ? "SURPRISE" : "YOUR RACK");
            for (int i = 0; i < NSLOTS; i++)
                if (engine_fx(i) && engine_on(i)) { c.fx[c.nfx] = engine_fx(i); c.fx_lv[c.nfx++] = ui.m.slot[i]; }
            c.saving = catch_saving();
            catch_trim(&c.trim_a, &c.trim_b);
            c.trim_sel = catch_trim_sel();
            c.trimmed = catch_trimmed();
            c.trim_s = catch_trim_seconds() / catch_speed_ratio();   /* as long as it will be when saved */
            c.take_s /= catch_speed_ratio();
            c.speed = catch_speed_label();
            c.normal = catch_speed() == CATCH_NORMAL;
            c.back = catch_backwards();
            c.tape_v = catch_speed_now();
            c.toast = toast;
            c.toast_a = ui.toast_a;
            c.brightness = brightness;
            c.help = help_on;
            c.sticks = ui.sticks;
            screen_catch(fb, &c);
        } else if (mode == M_VIEW && !help_on) {
            static float sl[1024], sr[1024], bar;
            static char pname[48];
            engine_scope(sl, sr, 1024);
            view_feed(sl, sr, 1024, (float)dt);
            float want = view_bar_pinned || now < view_bar_until ? 1.f : 0.f;
            bar += (want - bar) * fminf(1.f, (float)dt * 4.f);
            snprintf(pname, sizeof(pname), "%02d %s", cur_patch + 1, ui.patch_name);
            ViewUi v = { now, view_style, view_palette, view_drift, bar, pname, ui.muted, brightness, toast, ui.toast_a };
            view_draw(fb, &v);
        } else
            screen_draw(fb, &ui);
        {   /* the tabs along the bottom: CATCH  RACK  VISUAL */
            static float vis_bar;
            if (help_on) vis_bar = 0;   /* the guide needs the room */
            else if (mode == M_CATCH) screen_tabs(fb, 0, 1.f);
            else if (mode == M_CHAIN) screen_tabs(fb, 1, 1.f);
            else if (mode == M_VIEW) {
                float want = view_bar_pinned || now < view_bar_until ? 1.f : 0.f;
                vis_bar += (want - vis_bar) * fminf(1.f, (float)dt * 4.f);
                screen_tabs(fb, 2, vis_bar);
            }
        }
        {   /* the volume buttons. On the adapter SKIFF turns its own output (the
             * system can't); the speaker is the system's job. */
            static int vpct, vmute;
            static double vshow = -10;
            AudioStatus as;
            audio_status(&as);
            int adapter = as.out_ok && !strcmp(as.out_label, "ADAPTER") && volkeys_found();
            int steps = volkeys_poll(now), sp, sm;
            int sys = volmon_changed(&sp, &sm);
            if (adapter) {
                if (steps) {
                    int v = adapter_vol + steps;
                    adapter_vol = v < 0 ? 0 : v > VOL_STEPS ? VOL_STEPS : v;
                    vpct = adapter_vol * 100 / VOL_STEPS; vmute = 0; vshow = now;
                }
            } else if (sys) { vpct = sp; vmute = sm; vshow = now; }
            double age = now - vshow;
            float va = age < 0.12 ? (float)(age / 0.12) : age < 1.6 ? 1.f : age < 2.0 ? (float)((2.0 - age) / 0.4) : 0.f;
            if (volume_popup) screen_volume(fb, vpct, vmute, va);
        }
        {
            char rd[24];
            warp_readout(rd, sizeof(rd));
            const char *tag = gest_rec ? "REC" : gest_play ? "LOOP" : warp_held ? "HOLD" : "";
            screen_warp(fb, warp_x, warp_y, warp_mode_name(warp_mode()), rd, tag, warp_a);
        }
        SDL_UpdateTexture(tex, NULL, fb, SCR_W * 4);
        show_frame(ren, tex);

        double spent = clock_now() - now;
        if (spent < 0.033) SDL_Delay((Uint32)((0.033 - spent) * 1000));
    }

    if (mode == M_CATCH) leave_catch(M_CHAIN);
    save_state();
    if (exit_code == 10) { splash_t0 = clock_now() - 3.0; splash_frame("POWERING OFF"); SDL_Delay(600); }
    volmon_stop();
    volkeys_close();
    audio_stop();
    line_mix_restore();   /* the adapter's own volume, as it was */
    engine_shutdown();
    free(fb);
    if (pad) SDL_GameControllerClose(pad);
    if (joy) SDL_JoystickClose(joy);
    SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    nlog(exit_code == 10 ? "bye: powering off" : "bye");
    nlog_close();
    return exit_code;
}
