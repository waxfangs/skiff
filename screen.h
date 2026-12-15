/* SKIFF - what's on the screen */
#ifndef SKIFF_SCREEN_H
#define SKIFF_SCREEN_H
#include <stdint.h>
#include "engine.h"
#include "audio.h"
#include "draw.h"

enum { M_CHAIN, M_MENU, M_SETTINGS, M_MOVE, M_PICKER, M_PATCHES, M_NAME, M_VIEW, M_CATCH };
enum { MENU_SETTINGS, MENU_CHANGE, MENU_MOVE, MENU_ONOFF, MENU_REMOVE, MENU_COUNT };

typedef struct {
    double t;
    float dt;
    int mode;                   /* M_CHAIN ... */
    int sel_slot, sel_param;
    int menu_sel, remove_confirm;
    int patch, edited, scratch;  /* scratch: an unsaved Surprise chain */
    const char *patch_name;
    int battery, charging;       /* battery -1 = unknown */
    Meters m;
    AudioStatus a;
    float trim_db;
    float vol;                  /* SKIFF's volume on the adapter, 0..1; -1: the system's volume */
    int input_mode, muted;
    int brightness;             /* 0..4 */
    const char *toast;
    float toast_a;
    /* overlays */
    int pick_cat, pick_item;
    int patch_sel;
    /* naming keyboard */
    const char *name_text, *name_title;
    int key_row, key_col;
    int help;
    int is_pi;              /* running on the Raspberry Pi box */
    float temp_c;           /* its chip, -1 unknown */
    int low_power, slowed;  /* the supply can't keep up / the chip is holding back */
    int sticks;             /* the pad has sticks (Brick Pro, Xbox): the guide mentions WARP */
    int stock;              /* the stock TrimUI system: the picker's L1/R1 change the kind */
} UiState;

/* CATCH's screen */
typedef struct {
    double t;
    int state;              /* CATCH_READY ... */
    float level;            /* the mic right now, 0..1 */
    float rec_s, take_s, play_pos;
    int playing;
    int mic;                /* the adapter's mic is open */
    const float *peaks;     /* READY: the look-back's */
    int npeaks;
    int before;             /* how many of them came before A was pressed */
    const unsigned char *loud_at;   /* where the take is too loud, one for each peak */
    int take_loud, loud;    /* somewhere between the markers / the mic, just now */
    int listen;             /* hearing the mic: 0 no, 1 dry, 2 through effects */
    int gain_db, cut;       /* the mic's gain and low cut (CUT_OFF ...) */
    int saved_dry, saved_fx, saving;   /* on the card: the dry take / the take through these effects; being written */
    int print;              /* saving with effects: PRINT_IDLE ... */
    float print_pos, print_s, print_tail;   /* 0..1 through the take / seconds kept / seconds of echoes so far */
    float trim_a, trim_b;   /* the IN and OUT markers, 0..1 of the take */
    int trim_sel, trimmed;  /* the marker the D-pad moves (0 IN, 1 OUT) / one has been moved in */
    float trim_s;           /* the length between them, at this speed (take_s too) */
    const char *speed;      /* the tape speed, "1/2X" */
    int normal, back;       /* it's normal speed / it runs backwards */
    float tape_v;           /* what the tape is doing right now, for the reels */
    const char *toast;
    float toast_a;
    int brightness;
    int through;            /* side 2 of the tape: the take plays through the effects */
    int ringing;            /* the take has ended, its echoes are still sounding */
    const char *through_name;   /* which: your rack, a surprise, or a patch */
    char through_short[12];     /* "07", "YOUR RACK" or "SURPRISE" */
    int surprise;               /* it's a surprise */
    const FxDef *fx[NSLOTS];    /* the effects that are on, in order, and how much sound each makes */
    float fx_lv[NSLOTS];
    int nfx;
    int help, sticks;           /* the guide is up / the pad has sticks, so it mentions WARP */
} CatchUi;

/* the naming keyboard: four rows of letters, then SPACE / DELETE / DONE */
#define KB_ROWS 5
#define KB_COLS 10
static const char KB_KEYS[4][KB_COLS + 1] = { "ABCDEFGHIJ", "KLMNOPQRST", "UVWXYZ-'&.", "0123456789" };
static inline int kb_group(int col) { return col < 4 ? 0 : col < 7 ? 1 : 2; }   /* bottom row */

void screen_init(void);
void screen_draw(uint32_t *fb, const UiState *u);
/* the volume cue that pops up when the Brick's volume buttons are used; a = 0..1 */
void screen_volume(uint32_t *fb, int pct, int muted, float a);
/* the loading screen: t = seconds since launch, status = what it is doing */
void screen_splash(uint32_t *fb, double t, const char *status, int brightness);
Col  screen_hue(int category);
/* WARP's XY pad (top right): x,y -1..1, the tape speed, held = latched; a = 0..1 */
void screen_warp(uint32_t *fb, float x, float y, const char *mode, const char *readout, const char *tag, float a);
/* the button setup for a pad SKIFF doesn't know: skip_in > 0 shows the countdown for an optional step */
void screen_catch(uint32_t *fb, const CatchUi *c);
/* the tabs along the bottom: 0 CATCH, 1 RACK, 2 VISUAL; a = 0..1 */
void screen_tabs(uint32_t *fb, int which, float a);
void screen_learn(uint32_t *fb, const char *prompt, int step, int total, int skip_in, const char *note);

#endif
