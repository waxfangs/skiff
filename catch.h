/* SKIFF - CATCH: record a sound with a mic, play it back and save it as a WAV.
 * Stage 4 of CATCH (capture, trimming and saving). The effect chain comes next.
 *
 * While CATCH is open it owns the output: SKIFF's rack is faded out, the live
 * input is let go (it may be the same mic) and nothing plays while recording,
 * so there's no feedback. The mic is opened the way the MIC TEST found works on
 * the stock TrimUI system (16-bit, blocks of 1024) when SKIFF's usual way is refused. */
#ifndef SKIFF_CATCH_H
#define SKIFF_CATCH_H

#define CATCH_MAX_S 60
#define CATCH_PEAKS_PER_S 50           /* the waveform: one peak per 20 ms */
#define CATCH_MAX_PEAKS (CATCH_MAX_S * CATCH_PEAKS_PER_S)

enum { CATCH_READY, CATCH_REC, CATCH_TAKE, CATCH_NOMIC };

void catch_open(float rate);           /* entering CATCH (main thread) */
void catch_close(void);                /* leaving: mic closed, mixer put back */
void catch_poll(double now);           /* main loop, while CATCH is open */

int  catch_state(void);
void catch_record(void);               /* READY or TAKE: start a new take */
void catch_stop(void);                 /* REC: stop and keep it */
void catch_play_toggle(void);
int  catch_playing(void);
int  catch_just_filled(void);          /* the take reached the 60 s limit (asked once) */

float catch_level(void);               /* the mic right now, 0..1 peak */
float catch_rec_seconds(void);
float catch_take_seconds(void);
float catch_play_pos(void);            /* 0..1 through the take */
const float *catch_peaks(int *n);      /* the take's (or recording's) waveform */
const char *catch_mic_error(void);
const char *catch_mic_note(void);      /* which mic / which side, for the screen */

/* the level: 0..max; above boost_from it's the digital boost. -1: no control (or the adapter) */
int  catch_gain(int *max, int *boost_from);
void catch_gain_step(int dir);

/* the input: the Brick's own mic or the adapter's mic jack */
int  catch_adapter_present(void);
int  catch_input_adapter(void);
int  catch_switch_input(void);         /* 1 switched, -1 no adapter, 0 not now (recording) */

/* each take is made louder so its loudest moment is just under full */
float catch_take_raised(void);         /* dB */
int   catch_just_kept(float *db);      /* a new take was kept (asked once) */

/* saving: the take goes to a CATCH folder at the top of the SD card as a WAV
 * (mono, 24-bit). It's written in the background so the screen doesn't stall. */
int  catch_save(void);                 /* 1 started, 0 no take, 2 already saved, -1 still saving */
int  catch_saving(void);
int  catch_take_saved(void);           /* this take is on the card */
const char *catch_save_dir(void);      /* where takes go, for the log and the screen */
int  catch_just_saved(char *msg, int size);   /* 1 saved (msg: the file name), -1 failed (msg: why); asked once */

/* trimming: a START and an END marker on the take. Playing and saving use
 * just the part between them; the take itself is never cut, so a marker can
 * always be moved back out. */
void  catch_trim(float *start, float *end);   /* where they are, 0..1 of the take */
int   catch_trim_sel(void);                    /* the marker the D-pad moves: 0 START, 1 END */
void  catch_trim_select(int which);
int   catch_trim_move(int dir, int held);     /* held: 0 one nudge, then counts up while held; 0 if not now */
int   catch_trimmed(void);                     /* a marker has been moved in from the edge */
float catch_trim_seconds(void);                /* the length between them */

/* audio thread: 1 while CATCH owns the output; fills l/r with the take or silence */
int  catch_active(void);
void catch_fill(float *l, float *r, int n);

#endif
