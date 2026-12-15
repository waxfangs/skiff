/* SKIFF - CATCH: record a sound with the adapter's mic, play it back and save it as a WAV.
 * Capture, trimming, hearing it through the effects, and saving it dry or with them.
 *
 * While CATCH is open it owns the output: SKIFF's rack is faded out, the live
 * input is let go (it may be the same mic) and nothing plays while recording,
 * so there's no feedback.
 */
#ifndef SKIFF_CATCH_H
#define SKIFF_CATCH_H

#define CATCH_MAX_S 60
#define CATCH_TAIL_S 15               /* a save with effects keeps at most this much ringing after the take */
#define CATCH_PEAKS_PER_S 50           /* the waveform: one peak per 20 ms */
#define CATCH_MAX_PEAKS (CATCH_MAX_S * CATCH_PEAKS_PER_S)

enum { CATCH_READY, CATCH_REC, CATCH_TAKE, CATCH_NOMIC };

void catch_open(float rate);           /* entering CATCH (main thread) */
void catch_close(void);                /* leaving: mic closed, mixer put back */
void catch_poll(double now);           /* main loop, while CATCH is open */

int  catch_state(void);
void catch_record(void);               /* READY or TAKE: start a new take */
void catch_stop(void);                 /* REC: stop and keep it */
void catch_clear(void);                /* TAKE: let it go; back to READY (or NOMIC), nothing records */
void catch_play_toggle(void);
void catch_play_start(void);            /* from the start (the OUT marker if it runs backwards), even if already playing */
void catch_fade_out(void);              /* stop with a 5 ms fade */
void catch_stop_play(void);            /* cut at once (the output is faded down around it) */

/* Tape speed: the take plays and saves slower, faster or backwards. Playing, it
 * glides to the new speed like a hand on the reel. The take itself is never
 * changed. A new take starts at normal speed, forwards. */
enum { CATCH_SPEEDS = 8, CATCH_NORMAL = 5 };   /* 1/4 1/3 1/2 2/3 3/4 1 1.5 2 */
int   catch_speed(void);               /* which, 0 .. CATCH_SPEEDS - 1 */
int   catch_speed_step(int dir);       /* 1 changed, 0 already the slowest / fastest (or no take) */
int   catch_backwards(void);
void  catch_flip_direction(void);
float catch_speed_ratio(void);         /* 0.25 .. 2 */
float catch_speed_now(void);           /* what the tape is doing this moment, below 0 = backwards: for the reels */
const char *catch_speed_label(void);   /* "1/2X" */

/* 1: the take plays through the rack's effects instead of straight out */
void catch_set_through(int on);
int  catch_through(void);
int  catch_playing(void);
int  catch_just_filled(void);          /* the take reached the 60 s limit (asked once) */

float catch_level(void);               /* the mic right now, 0..1 peak */
float catch_rec_seconds(void);
float catch_take_seconds(void);
float catch_play_pos(void);            /* 0..1 through the take */
const float *catch_peaks(int *n);      /* the take's (or recording's) waveform */

/* 1 if the adapter's mic is open */
int  catch_has_mic(void);

/* saving: the take goes to a CATCH folder at the top of the SD card as a WAV
 * (mono, 24-bit). It's written in the background so the screen doesn't stall. */
int  catch_save(void);                 /* 1 started, 0 no take, 2 already saved, -1 still saving */
int  catch_saving(void);
int  catch_take_saved(void);           /* this take, at this speed, is on the card */
int  catch_take_kept(void);            /* ... at any speed, so clearing it loses no recording */
const char *catch_save_dir(void);      /* where takes go, for the log and the screen */
int  catch_just_saved(char *msg, int size);   /* 1 saved (msg: the file name), -1 failed (msg: why); asked once */

/* saving with effects ("printing"): the take plays once through the rack while
 * what comes out is kept, stereo, before the volume. It goes on until the
 * echoes have died away, CATCH_TAIL_S at most (the last 3 s fade). Then the
 * main loop calls catch_print_save, which writes it like any other save.
 * tag names the effects in the file name: "fx07", "rack", "amber_lantern" (a surprise). The main thread calls
 * all of these but catch_print_feed. */
enum { PRINT_IDLE, PRINT_WAIT, PRINT_TAKE, PRINT_TAIL, PRINT_DONE };
int   catch_print_start(const char *tag);      /* 1 started, 0 no take, -1 still saving */
int   catch_print_state(void);
void  catch_print_cancel(void);                /* nothing is kept */
int   catch_print_save(void);                  /* DONE: write it; catch_just_saved tells how it went */
float catch_print_pos(void);                   /* 0..1 through the part between the markers */
float catch_print_seconds(void);               /* kept so far */
float catch_print_tail(void);                  /* seconds since the take ended */
int   catch_print_saved(const char *tag);      /* this take, at this speed, through these effects, is on the card */
void  catch_print_feed(float *l, float *r, int n);   /* audio thread: the rack's output */

/* trimming: a start and an end marker on the take (IN and OUT on the screen). Playing and saving use
 * just the part between them; the take itself is never cut, so a marker can
 * always be moved back out. */
void  catch_trim(float *start, float *end);   /* where they are, 0..1 of the take */
int   catch_trim_sel(void);                    /* the marker the D-pad moves: 0 IN, 1 OUT */
void  catch_trim_select(int which);
int   catch_trim_move(int dir, int held);     /* held: 0 one nudge, then counts up while held; 0 if not now */
int   catch_trimmed(void);                     /* a marker has been moved in from the edge */
float catch_trim_seconds(void);                /* the length between them, at normal speed */

/* audio thread: 1 while CATCH owns the output; fills l/r with the take or silence */
int  catch_active(void);
void catch_fill(float *l, float *r, int n);

#endif
