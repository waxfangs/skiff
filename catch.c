/* SKIFF - CATCH (see catch.h) */
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include <errno.h>
#include <time.h>
#include <fcntl.h>
#include <dirent.h>
#include <unistd.h>
#include <sys/stat.h>
#include "catch.h"
#include "audio.h"
#include "log.h"
#include "warp.h"

#define FADE 240                       /* 5 ms at 48 kHz: playback starts and stops without a click */

static int rate = 48000, max_frames;   /* max_frames: the longest take */
static int raw_frames;                 /* what raw holds: the longest take at the slowest speed, and its echoes */
static float *raw;                     /* the recording as it comes in, and later the take with its effects: interleaved stereo */
static float *take;                    /* the kept take: one channel */
static volatile int raw_n, take_n;
static volatile int storing;           /* the capture callback keeps what it hears */
static volatile float level;
static float peaks[CATCH_MAX_PEAKS];
static volatile int npeaks;
static float peak_acc;
static int peak_cnt;

static SDL_AudioDeviceID mic;
static int in_ch = 2, in_s16;
static int state = CATCH_READY;
static volatile int is_open;
static int filled_note;
static char err[160], note[64];

/* saving, on its own thread */
static SDL_Thread *saver;
static volatile int saving;
static volatile int save_result;       /* 1 saved, -1 failed: waiting to be asked */
static int take_id, saved_id = -1;     /* which take is on the card */
static unsigned saved_as;              /* at which speeds: a bit for each, see speed_bit */
static char save_dir[256], save_msg[160];
static int job_fx, job_n;              /* what the saver writes: the dry take, or job_n frames with effects */
static int job_speed, job_back;        /* ... and the speed it was at */
static char take_base[32];             /* this recording's name on the card, "catch_1214_01"; empty until it's saved */
static void wait_saver(void);

/* saving with effects: the rack's output, kept in raw */
#define QUIET_LV 0.0003f               /* -70 dB */
#define QUIET_S 3.2f                   /* this long without a sound is the end: the longest delay is 3 s */
#define TAIL_FADE_S 3
static volatile int print_state;
static volatile int print_n;           /* frames kept */
static int print_wait, print_take_n, print_loud;   /* frames waited / kept when the take ended / up to the last sound */
static char print_tag[24];
#define MAX_PRINTED 256                /* every patch, your rack, and plenty of surprises */
static char printed[MAX_PRINTED][48];  /* the effects printed_id has been saved through */
static int nprinted, printed_id = -1;

/* trimming: the part of the take between the markers, in frames */
static volatile int trim_a, trim_b;
static int trim_sel;                   /* 0 START, 1 END */
#define TRIM_GAP_S 0.05f               /* the markers stay at least 50 ms apart */

/* playback, on the output thread */
static volatile int playing;
static volatile double play_at;        /* frames into the take */
static volatile int speed = CATCH_NORMAL, back;
static volatile float tape_v = 1.f;    /* the speed right now, below 0 = backwards: glides to the chosen one */
static int fade_left, fading_out;
static volatile int through;           /* the take goes through the rack's effects */

/* CATCH records from the USB adapter's mic jack only. Its level is set on the mic. */
static double next_look;               /* when to check the adapter is (still) there */

/* ---------- tape speed ---------- */

/* each a musical step from normal: two octaves down, an octave and a fifth, ... an octave up */
static const struct { float ratio; const char *label, *file; } SPEED[CATCH_SPEEDS] = {
    { 1.f / 4.f, "1/4X", "quarter" }, { 1.f / 3.f, "1/3X", "third" }, { 1.f / 2.f, "1/2X", "half" }, { 2.f / 3.f, "2/3X", "twothirds" },
    { 3.f / 4.f, "3/4X", "threequarter" }, { 1.f, "1X", "" }, { 1.5f, "1.5X", "fast" }, { 2.f, "2X", "double" } };

static float target_v(void) { return back ? -SPEED[speed].ratio : SPEED[speed].ratio; }
static unsigned speed_bit(int sp, int bk) { return 1u << (sp * 2 + (bk ? 1 : 0)); }

/* for a file's name: "_half", "_half_rev", "_rev", or nothing */
static void speed_file(char *out, int size, int sp, int bk)
{
    snprintf(out, (size_t)size, "%s%s%s", SPEED[sp].file[0] ? "_" : "", SPEED[sp].file, bk ? "_rev" : "");
}

int   catch_speed(void) { return speed; }
int   catch_backwards(void) { return back; }
float catch_speed_ratio(void) { return SPEED[speed].ratio; }
float catch_speed_now(void) { return playing ? tape_v : 0.f; }
const char *catch_speed_label(void) { return SPEED[speed].label; }

int catch_speed_step(int dir)
{
    int to = speed + dir;
    if (state != CATCH_TAKE || print_state != PRINT_IDLE || to < 0 || to >= CATCH_SPEEDS) return 0;
    speed = to;
    return 1;
}

void catch_flip_direction(void)
{
    if (state == CATCH_TAKE && print_state == PRINT_IDLE) back = !back;
}

/* The take at any spot between its samples, for a tape running at v: a windowed
 * sinc, so slowing down adds no grit. Faster than normal, what would end up
 * too high to fit is filtered out first. */
#define SINC_HALF 16
#define SINC_RES 256
static float sinc_tab[SINC_HALF * SINC_RES + 2];

static void sinc_init(void)
{
    if (sinc_tab[0] != 0.f) return;
    for (int i = 0; i < SINC_HALF * SINC_RES; i++) {
        double x = i / (double)SINC_RES, p = 3.14159265358979 * x;
        sinc_tab[i] = i ? (float)(sin(p) / p * (0.5 + 0.5 * cos(p / SINC_HALF))) : 1.f;
    }
}

static float take_at(double pos, float v)
{
    int c = (int)floor(pos);
    float f = (float)(pos - c), w = fabsf(v) > 1.f ? 1.f / fabsf(v) : 1.f, sum = 0;
    if (f < 1e-6f && w == 1.f) return c >= 0 && c < take_n ? take[c] : 0.f;
    int reach = (int)ceilf(SINC_HALF / w);
    for (int k = c - reach + 1; k <= c + reach; k++) {
        if (k < 0 || k >= take_n) continue;
        float x = fabsf((float)(k - c) - f) * w * SINC_RES;
        int i = (int)x;
        if (i >= SINC_HALF * SINC_RES) continue;
        sum += take[k] * (sinc_tab[i] + (sinc_tab[i + 1] - sinc_tab[i]) * (x - (float)i));
    }
    return sum * w;
}

/* the part between two markers, at a speed, into out; how many frames. The
 * saver's own loop, so it's exactly what playing it sounds like. */
static int render(float *out, int most, int a, int b, int sp, int bk)
{
    double v = SPEED[sp].ratio;
    int n = (int)((b - a) / v);
    if (n > most) n = most;
    for (int i = 0; i < n; i++) out[i] = take_at(bk ? b - 1 - i * v : a + i * v, (float)v);
    return n;
}

/* ---------- the mic ---------- */

static void capture_cb(void *ud, Uint8 *stream, int len)
{
    (void)ud;
    int frames = len / (in_ch * (in_s16 ? 2 : 4));
    int n = raw_n, keep = storing ? (frames < max_frames - n ? frames : max_frames - n) : 0;
    float pk = 0;
    for (int i = 0; i < frames; i++) {
        float lr[2];
        for (int c = 0; c < 2; c++) {
            int k = i * in_ch + (in_ch > 1 ? c : 0);
            lr[c] = in_s16 ? ((const Sint16 *)stream)[k] / 32768.f : ((const float *)stream)[k];
        }
        float a = fmaxf(fabsf(lr[0]), fabsf(lr[1]));
        if (a > pk) pk = a;
        if (i < keep) {
            raw[(size_t)(n + i) * 2] = lr[0];
            raw[(size_t)(n + i) * 2 + 1] = lr[1];
            if (a > peak_acc) peak_acc = a;
            if (++peak_cnt >= rate / CATCH_PEAKS_PER_S && npeaks < CATCH_MAX_PEAKS) {
                peaks[npeaks] = peak_acc;
                __atomic_store_n(&npeaks, npeaks + 1, __ATOMIC_RELEASE);
                peak_acc = 0; peak_cnt = 0;
            }
        }
    }
    level = pk;
    if (keep > 0) __atomic_store_n(&raw_n, n + keep, __ATOMIC_RELEASE);
}

static int has_ci(const char *hay, const char *needle)
{
    size_t n = strlen(needle);
    for (; *hay; hay++) {
        size_t i = 0;
        while (i < n && hay[i] && tolower((unsigned char)hay[i]) == tolower((unsigned char)needle[i])) i++;
        if (i == n) return 1;
    }
    return 0;
}

/* the adapter's input, if one is plugged in: SDL's name for it, or else the
 * first USB sound card that can record (its id, to open it directly) */
static const char *find_adapter(void)
{
    int ni = SDL_GetNumAudioDevices(1);
    for (int i = 0; i < ni; i++) {
        const char *d = SDL_GetAudioDeviceName(i, 1);
        if (d && has_ci(d, "usb")) return d;
    }
    return NULL;
}

static int usb_card(char *alsa, int size)
{
    FILE *f = fopen("/proc/asound/cards", "r");
    if (!f) return 0;
    char line[256];
    int found = 0;
    while (!found && fgets(line, sizeof(line), f)) {
        int num;
        char id[32], drv[32], path[64];
        if (sscanf(line, " %d [%31[^] ] %*[^:]: %31s", &num, id, drv) != 3 || !has_ci(drv, "usb")) continue;
        snprintf(path, sizeof(path), "/proc/asound/card%d/pcm0c", num);
        if (access(path, F_OK) != 0) continue;
        snprintf(alsa, (size_t)size, "plughw:CARD=%s,DEV=0", id);
        found = 1;
    }
    fclose(f);
    return found;
}

static int adapter_present(void)
{
    char alsa[64];
    return find_adapter() != NULL || usb_card(alsa, sizeof(alsa));
}

static SDL_AudioDeviceID try_open(const char *name, const char *alsa, int s16, int ch, int samples)
{
    SDL_AudioSpec want, have;
    SDL_zero(want); SDL_zero(have);
    want.freq = rate;
    want.format = s16 ? AUDIO_S16SYS : AUDIO_F32SYS;
    want.channels = (Uint8)ch;
    want.samples = (Uint16)samples;
    want.callback = capture_cb;
    in_ch = ch; in_s16 = s16;
    if (alsa) setenv("AUDIODEV", alsa, 1);
    SDL_AudioDeviceID id = SDL_OpenAudioDevice(name, 1, &want, &have, 0);
    if (alsa) unsetenv("AUDIODEV");
    return id;
}

static int open_mic(void)
{
    char alsa[64];
    const char *nm = find_adapter(), *dev = NULL;
    if (!nm) {
        if (!usb_card(alsa, sizeof(alsa))) { snprintf(err, sizeof(err), "NO ADAPTER FOUND"); return 0; }
        dev = alsa;
    }
    mic = try_open(nm, dev, 0, 2, 512);
    if (!mic) mic = try_open(nm, dev, 1, 2, 1024);
    if (!mic) mic = try_open(nm, dev, 1, 1, 1024);
    if (!mic) { snprintf(err, sizeof(err), "%s", SDL_GetError()); nlog("catch: adapter refused: %s", err); return 0; }
    err[0] = 0;
    nlog("catch: adapter mic open (%s, %s, %d ch)", nm ? nm : dev, in_s16 ? "16-bit" : "float", in_ch);
    SDL_PauseAudioDevice(mic, 0);
    return 1;
}

static void close_mic(void)
{
    if (!mic) return;
    SDL_CloseAudioDevice(mic);
    mic = 0;
    level = 0;
}

int catch_has_mic(void) { return mic != 0; }

/* ---------- open / close ---------- */

void catch_open(float r)
{
    if (is_open) return;
    rate = r > 0 ? (int)r : 48000;
    max_frames = CATCH_MAX_S * rate;
    raw_frames = (int)((float)max_frames / SPEED[0].ratio) + CATCH_TAIL_S * rate;
    if (!raw) raw = malloc((size_t)raw_frames * 2 * sizeof(float));   /* about 100 MB, but only what's used is really taken */
    if (!take) take = malloc((size_t)max_frames * sizeof(float));
    sinc_init();
    if (!raw || !take) { state = CATCH_NOMIC; snprintf(err, sizeof(err), "NOT ENOUGH MEMORY"); return; }
    audio_hold_input(1);               /* SKIFF's live input lets go: it may be this same mic */
    storing = 0;
    level = 0;
    /* a take from before stays playable and savable without the adapter */
    if (!open_mic()) { nlog("catch: no mic: %s", err); state = take_n > 0 ? CATCH_TAKE : CATCH_NOMIC; }
    else if (state == CATCH_NOMIC) state = take_n > 0 ? CATCH_TAKE : CATCH_READY;
    next_look = 0;
    is_open = 1;
}

void catch_close(void)
{
    if (!is_open) return;
    catch_print_cancel();
    wait_saver();
    printed_id = -1;                   /* the rack may be changed before coming back */
    if (state == CATCH_REC) catch_stop();
    audio_lock();
    playing = 0;
    through = 0;
    is_open = 0;
    audio_unlock();
    close_mic();
    audio_hold_input(0);
}

int catch_active(void) { return is_open; }
int catch_state(void) { return state; }
int catch_playing(void) { return playing; }
float catch_level(void) { return level; }
float catch_rec_seconds(void) { return (float)raw_n / (float)rate; }
float catch_take_seconds(void) { return (float)take_n / (float)rate; }
float catch_play_pos(void) { return take_n > 0 ? (float)(play_at / take_n) : 0.f; }
const float *catch_peaks(int *n) { *n = __atomic_load_n(&npeaks, __ATOMIC_ACQUIRE); return peaks; }
int catch_just_filled(void) { int f = filled_note; filled_note = 0; return f; }

/* ---------- recording ---------- */

void catch_record(void)
{
    if (!mic || state == CATCH_REC) return;
    catch_print_cancel();
    wait_saver();                      /* the take being saved stays as it is until it's on the card */
    audio_lock();
    playing = 0;
    audio_unlock();
    SDL_LockAudioDevice(mic);
    raw_n = 0;
    npeaks = 0;
    peak_acc = 0; peak_cnt = 0;
    storing = 1;
    SDL_UnlockAudioDevice(mic);
    take_n = 0;
    take_base[0] = 0;
    state = CATCH_REC;
}

/* Keep the take: one channel. Some mics are on one side only, so a side
 * that's far quieter than the other is left out; otherwise the two are mixed.
 * The tiny offset some mics have is taken off so the take sits on zero. */
static void keep_take(void)
{
    int n = raw_n;
    double e[2] = { 0, 0 };
    for (int i = 0; i < n; i++) { e[0] += raw[2 * i] * raw[2 * i]; e[1] += raw[2 * i + 1] * raw[2 * i + 1]; }
    double ratio = (e[0] + 1e-12) / (e[1] + 1e-12);
    int side = ratio > 100.0 ? 0 : ratio < 0.01 ? 1 : -1;   /* 20 dB apart: just the loud side */
    double sum = 0;
    for (int i = 0; i < n; i++) {
        float x = side == 0 ? raw[2 * i] : side == 1 ? raw[2 * i + 1] : 0.5f * (raw[2 * i] + raw[2 * i + 1]);
        take[i] = x;
        sum += x;
    }
    float dc = n > 0 ? (float)(sum / n) : 0.f;
    for (int i = 0; i < n; i++) take[i] -= dc;
    /* the level stays as it was recorded */
    snprintf(note, sizeof(note), "%s", side == 0 ? "LEFT SIDE" : side == 1 ? "RIGHT SIDE" : "BOTH SIDES");
    /* the waveform, from the kept take */
    int per = rate / CATCH_PEAKS_PER_S, np = 0;
    for (int s = 0; s < n && np < CATCH_MAX_PEAKS; s += per, np++) {
        float pk = 0;
        for (int i = s; i < s + per && i < n; i++) if (fabsf(take[i]) > pk) pk = fabsf(take[i]);
        peaks[np] = pk;
    }
    npeaks = np;
    take_n = n;
    trim_a = 0; trim_b = n; trim_sel = 0;   /* a new take starts untrimmed, at normal speed */
    speed = CATCH_NORMAL; back = 0;
    take_id++;                         /* a new take: not on the card yet */
    nlog("catch: take %.1f s, %s", n / (double)rate, note);
}

void catch_stop(void)
{
    if (state != CATCH_REC) return;
    if (mic) SDL_LockAudioDevice(mic);
    storing = 0;
    if (mic) SDL_UnlockAudioDevice(mic);
    if (raw_n < rate / 10) {           /* under a tenth of a second: nothing worth keeping */
        raw_n = 0; npeaks = 0; take_n = 0;
        state = CATCH_READY;
        return;
    }
    keep_take();
    state = CATCH_TAKE;
    catch_play_toggle();               /* hear it straight away */
}

void catch_clear(void)
{
    if (state != CATCH_TAKE) return;
    catch_print_cancel();
    wait_saver();                      /* a file being written is finished first */
    audio_lock();
    playing = 0; fading_out = 0;
    play_at = 0;
    take_n = 0;
    trim_a = trim_b = 0; trim_sel = 0;
    speed = CATCH_NORMAL; back = 0;
    audio_unlock();
    raw_n = 0; npeaks = 0;
    take_base[0] = 0;
    if (mic) state = CATCH_READY;
    else { state = CATCH_NOMIC; snprintf(err, sizeof(err), "NO ADAPTER FOUND"); }   /* catch_poll makes it READY once it's back */
    nlog("catch: take cleared");
}

void catch_poll(double now)
{
    if (state == CATCH_REC && raw_n >= max_frames) { filled_note = 1; catch_stop(); }
    if (!is_open || !take || now < next_look) return;
    next_look = now + 1.0;             /* the adapter can come and go while CATCH is open */
    if (mic && !adapter_present()) {
        if (state == CATCH_REC) catch_stop();
        close_mic();
        nlog("catch: adapter unplugged");
        if (take_n <= 0) { state = CATCH_NOMIC; snprintf(err, sizeof(err), "NO ADAPTER FOUND"); }
    } else if (!mic && adapter_present() && open_mic() && state == CATCH_NOMIC)
        state = CATCH_READY;
}

/* ---------- saving ---------- */

static int is_dir(const char *p)
{
    struct stat sb;
    return stat(p, &sb) == 0 && S_ISDIR(sb.st_mode);
}

/* The top of the SD card: /mnt/SDCARD on the stock TrimUI system, /userdata on
 * Knulli. Anywhere else (or SKIFF_CATCH_DIR set), next to SKIFF. */
static void find_save_dir(void)
{
    if (save_dir[0]) return;
    const char *env = getenv("SKIFF_CATCH_DIR");
    if (env && *env) { snprintf(save_dir, sizeof(save_dir), "%s", env); return; }
    static const char *ROOTS[] = { "/mnt/SDCARD", "/userdata" };
    for (int i = 0; i < 2; i++)
        if (is_dir(ROOTS[i])) { snprintf(save_dir, sizeof(save_dir), "%s/CATCH", ROOTS[i]); return; }
    snprintf(save_dir, sizeof(save_dir), "CATCH");
}

const char *catch_save_dir(void) { find_save_dir(); return save_dir; }

static void put16(unsigned char *p, unsigned v) { p[0] = v & 255; p[1] = (v >> 8) & 255; }
static void put32(unsigned char *p, unsigned v) { put16(p, v & 0xffff); put16(p + 2, v >> 16); }

/* ch interleaved channels as a 24-bit WAV; written to a .tmp first, so a half-written
 * file never carries the real name */
static int write_wav(const char *path, const float *x, int n, int ch, int sr)
{
    char tmp[420];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) { snprintf(save_msg, sizeof(save_msg), "CAN'T WRITE TO THE CARD (%s)", strerror(errno)); return 0; }
    unsigned data = (unsigned)n * 3 * (unsigned)ch;
    unsigned char h[44];
    memcpy(h, "RIFF", 4); put32(h + 4, 36 + data); memcpy(h + 8, "WAVEfmt ", 8);
    put32(h + 16, 16); put16(h + 20, 1); put16(h + 22, (unsigned)ch);   /* PCM */
    put32(h + 24, (unsigned)sr); put32(h + 28, (unsigned)(sr * ch) * 3); put16(h + 32, (unsigned)ch * 3); put16(h + 34, 24);
    memcpy(h + 36, "data", 4); put32(h + 40, data);
    int ok = fwrite(h, 1, 44, f) == 44;
    unsigned char buf[4096 * 2 * 3];
    for (int s = 0; ok && s < n; s += 4096) {
        int m = n - s < 4096 ? n - s : 4096;
        for (int i = 0; i < m; i++) {
            int at = s + i;
            float g = 1.f;
            if (at < FADE) g *= (float)at / FADE;              /* a 5 ms fade at each end, so a trimmed edge never clicks */
            if (n - 1 - at < FADE) g *= (float)(n - 1 - at) / FADE;
            for (int c = 0; c < ch; c++) {
                float v = x[(size_t)at * ch + c] * g;
                if (v > 1.f) v = 1.f;
                if (v < -1.f) v = -1.f;
                long q = lrintf(v * 8388607.f);
                unsigned char *p = buf + 3 * (i * ch + c);
                p[0] = q & 255; p[1] = (q >> 8) & 255; p[2] = (q >> 16) & 255;
            }
        }
        ok = fwrite(buf, (size_t)ch * 3, (size_t)m, f) == (size_t)m;
    }
    if (ok) ok = fflush(f) == 0 && fsync(fileno(f)) == 0;   /* really on the card, not just in memory */
    if (fclose(f) != 0) ok = 0;
    if (!ok) {
        snprintf(save_msg, sizeof(save_msg), "%s", errno == ENOSPC ? "THE CARD IS FULL" : "WRITING FAILED");
        remove(tmp);
        return 0;
    }
    if (rename(tmp, path) != 0) { snprintf(save_msg, sizeof(save_msg), "WRITING FAILED"); remove(tmp); return 0; }
    int d = open(save_dir, O_RDONLY);                      /* the new name, on the card too */
    if (d >= 0) { fsync(d); close(d); }
    return 1;
}

/* Every recording has a number: catch_MMDD_NN.wav is the dry take, and the same
 * name with _fx07 (a patch), _rack (your rack) or a surprise's name on the end is that take through
 * effects, so they sit together in the folder. This is the next number for today. */
static void new_base(char *out, int size)
{
    time_t now = time(NULL);
    struct tm tm;
    localtime_r(&now, &tm);
    char day[16];
    snprintf(day, sizeof(day), "catch_%02d%02d_", (tm.tm_mon + 1) % 100, tm.tm_mday % 100);
    int top = 0;
    DIR *d = opendir(save_dir);
    if (d) {
        struct dirent *e;
        while ((e = readdir(d))) {
            if (strncmp(e->d_name, day, strlen(day)) != 0) continue;
            int k = atoi(e->d_name + strlen(day));
            if (k > top && k < 100000) top = k;
        }
        closedir(d);
    }
    snprintf(out, (size_t)size, "%s%02d", day, top + 1);
}

static int taken(const char *name)
{
    char path[400];
    snprintf(path, sizeof(path), "%s/%s", save_dir, name);
    return access(path, F_OK) == 0;
}

/* what a save with effects is remembered by: the speed and the effects */
static void print_key(char *out, int size, const char *tag, int sp, int bk)
{
    char sf[24];
    speed_file(sf, sizeof(sf), sp, bk);
    snprintf(out, (size_t)size, "%s_%s", sf, tag);
}

static int was_printed(const char *tag)
{
    for (int i = 0; i < nprinted; i++) if (!strcmp(printed[i], tag)) return 1;
    return 0;
}

static void note_printed(int id)
{
    if (printed_id != id) { printed_id = id; nprinted = 0; }   /* another take, or other markers */
    char key[48];
    print_key(key, sizeof(key), print_tag, job_speed, job_back);
    if (nprinted < MAX_PRINTED && !was_printed(key)) snprintf(printed[nprinted++], sizeof(printed[0]), "%s", key);
}

static int save_thread(void *ud)
{
    (void)ud;
    int id = take_id, result = -1;
    const float *x = raw;
    int n = job_n;
    if (!job_fx) {                     /* just the part between the markers */
        x = take + trim_a;
        n = trim_b - trim_a;
        if (job_speed != CATCH_NORMAL || job_back) { n = render(raw, raw_frames, trim_a, trim_b, job_speed, job_back); x = raw; }
    }
    find_save_dir();
    if (mkdir(save_dir, 0777) != 0 && errno != EEXIST) {
        snprintf(save_msg, sizeof(save_msg), "CAN'T MAKE THE CATCH FOLDER (%s)", strerror(errno));
    } else {
        char base[32], sf[24], name[112], path[400];
        speed_file(sf, sizeof(sf), job_speed, job_back);
        snprintf(base, sizeof(base), "%s", take_base);
        if (!base[0]) new_base(base, sizeof(base));
        if (job_fx) {
            snprintf(name, sizeof(name), "%s%s_%s.wav", base, sf, print_tag);
            for (int k = 2; taken(name) && k < 1000; k++) snprintf(name, sizeof(name), "%s%s_%s_%d.wav", base, sf, print_tag, k);
        } else {
            snprintf(name, sizeof(name), "%s%s.wav", base, sf);
            if (taken(name)) {         /* saved before with other markers: a new sample, a new number */
                new_base(base, sizeof(base));
                snprintf(name, sizeof(name), "%s%s.wav", base, sf);
            }
        }
        snprintf(path, sizeof(path), "%s/%s", save_dir, name);
        if (taken(name)) snprintf(save_msg, sizeof(save_msg), "TOO MANY SAVES OF THIS TAKE");   /* never over another file */
        else if (write_wav(path, x, n, job_fx ? 2 : 1, rate)) {
            snprintf(save_msg, sizeof(save_msg), "%s", name);
            snprintf(take_base, sizeof(take_base), "%s", base);
            if (job_fx) note_printed(id);
            else {
                if (saved_id != id) saved_as = 0;
                saved_id = id;
                saved_as |= speed_bit(job_speed, job_back);
            }
            result = 1;
            nlog("catch: saved %s (%.1f s)", path, n / (double)rate);
        }
    }
    if (result < 0) nlog("catch: saving failed: %s", save_msg);
    __atomic_store_n(&save_result, result, __ATOMIC_RELEASE);
    __atomic_store_n(&saving, 0, __ATOMIC_RELEASE);
    return 0;
}

static void wait_saver(void)
{
    if (saver) { SDL_WaitThread(saver, NULL); saver = NULL; }
}

static void start_saver(int fx)
{
    wait_saver();
    job_fx = fx;
    job_speed = speed; job_back = back;
    saving = 1;
    save_result = 0;
    saver = SDL_CreateThread(save_thread, "catch-save", NULL);
    if (!saver) save_thread(NULL);     /* no thread: just do it here */
}

int catch_save(void)
{
    if (state != CATCH_TAKE || take_n <= 0) return 0;
    if (saving || print_state != PRINT_IDLE) return -1;
    if (catch_take_saved()) return 2;
    start_saver(0);
    return 1;
}

int catch_saving(void) { return __atomic_load_n(&saving, __ATOMIC_ACQUIRE); }
int catch_take_kept(void) { return take_n > 0 && saved_id == take_id; }
int catch_take_saved(void) { return catch_take_kept() && (saved_as & speed_bit(speed, back)); }

int catch_just_saved(char *msg, int size)
{
    if (catch_saving()) return 0;
    int r = __atomic_load_n(&save_result, __ATOMIC_ACQUIRE);
    if (!r) return 0;
    save_result = 0;
    if (msg) snprintf(msg, (size_t)size, "%s", save_msg);
    return r;
}

/* ---------- saving with effects ---------- */

int catch_print_start(const char *tag)
{
    if (state != CATCH_TAKE || take_n <= 0) return 0;
    if (saving || print_state != PRINT_IDLE) return -1;   /* the last one may still be in raw */
    wait_saver();
    snprintf(print_tag, sizeof(print_tag), "%s", tag);
    audio_lock();
    playing = 0; fading_out = 0;
    tape_v = target_v();
    play_at = back ? trim_b - 1 : trim_a;
    print_n = print_wait = print_take_n = print_loud = 0;
    print_state = PRINT_WAIT;
    audio_unlock();
    return 1;
}

int catch_print_state(void) { return __atomic_load_n(&print_state, __ATOMIC_ACQUIRE); }
float catch_print_seconds(void) { return (float)print_n / (float)rate; }
float catch_print_tail(void) { return print_state >= PRINT_TAIL ? (float)(print_n - print_take_n) / (float)rate : 0.f; }
int catch_print_saved(const char *tag)
{
    char key[48];
    print_key(key, sizeof(key), tag, speed, back);
    return take_n > 0 && !catch_saving() && printed_id == take_id && was_printed(key);
}

float catch_print_pos(void)
{
    if (print_state >= PRINT_TAIL) return 1.f;
    if (print_state != PRINT_TAKE || trim_b <= trim_a) return 0.f;
    float p = (float)((play_at - trim_a) / (trim_b - trim_a));
    return back ? 1.f - p : p;
}

void catch_print_cancel(void)
{
    audio_lock();
    if (print_state != PRINT_IDLE) { print_state = PRINT_IDLE; playing = 0; fading_out = 0; }
    audio_unlock();
}

int catch_print_save(void)
{
    if (catch_print_state() != PRINT_DONE) return 0;
    /* up to the last sound and a breath more, but never shorter than the take */
    int n = print_loud + rate / 4;
    if (n < print_take_n) n = print_take_n;
    if (n > print_n) n = print_n;
    print_state = PRINT_IDLE;
    if (print_loud == 0) {
        snprintf(save_msg, sizeof(save_msg), "NO SOUND CAME OUT OF THE EFFECTS");
        save_result = -1;
        return 1;
    }
    job_n = n;
    start_saver(1);
    return 1;
}

/* audio thread, after the rack has done its work on what catch_fill gave it */
void catch_print_feed(float *l, float *r, int n)
{
    int st = print_state;
    if (st == PRINT_DONE) { memset(l, 0, (size_t)n * sizeof(float)); memset(r, 0, (size_t)n * sizeof(float)); return; }
    if (st != PRINT_TAKE && st != PRINT_TAIL) return;
    if (st == PRINT_TAKE && !playing) { st = print_state = PRINT_TAIL; print_take_n = print_n + n; }
    int at = print_n, most = raw_frames;
    int end = st == PRINT_TAIL ? print_take_n + CATCH_TAIL_S * rate : most, full = 0;
    if (end > most) end = most;
    for (int i = 0; i < n; i++) {
        if (at >= end) { l[i] = r[i] = 0.f; full = 1; continue; }
        if (st == PRINT_TAIL && end - at < TAIL_FADE_S * rate) {   /* a sound that never dies away is faded out */
            float g = (float)(end - at) / (float)(TAIL_FADE_S * rate);
            l[i] *= g * g; r[i] *= g * g;
        }
        raw[(size_t)at * 2] = l[i];
        raw[(size_t)at * 2 + 1] = r[i];
        at++;
        if (fabsf(l[i]) > QUIET_LV || fabsf(r[i]) > QUIET_LV) print_loud = at;
    }
    print_n = at;
    int since = print_loud > print_take_n ? print_loud : print_take_n;
    if (st == PRINT_TAIL && (full || at >= end || at - since > (int)(QUIET_S * rate)))
        __atomic_store_n(&print_state, PRINT_DONE, __ATOMIC_RELEASE);
}

/* ---------- trimming ---------- */

void catch_trim(float *start, float *end)
{
    float n = take_n > 0 ? (float)take_n : 1.f;
    if (start) *start = trim_a / n;
    if (end) *end = take_n > 0 ? trim_b / n : 1.f;
}

int catch_trim_sel(void) { return trim_sel; }
void catch_trim_select(int which) { trim_sel = which ? 1 : 0; }
int catch_trimmed(void) { return take_n > 0 && (trim_a > 0 || trim_b < take_n); }
float catch_trim_seconds(void) { return (float)(trim_b - trim_a) / (float)rate; }

/* One nudge is about a pixel of the waveform (at least 10 ms); held, it
 * speeds up, so a long take can be crossed in a couple of seconds. */
int catch_trim_move(int dir, int held)
{
    if (state != CATCH_TAKE || take_n <= 0 || saving || print_state != PRINT_IDLE) return 0;   /* the file being written keeps its edges */
    int step = take_n / 600;
    if (step < rate / 100) step = rate / 100;
    if (held >= 30) step *= 12;
    else if (held >= 10) step *= 4;
    int gap = (int)(TRIM_GAP_S * rate);
    if (gap > take_n) gap = take_n;
    int a = trim_a, b = trim_b;
    if (trim_sel == 0) { a += dir * step; if (a < 0) a = 0; if (a > b - gap) a = b - gap; }
    else { b += dir * step; if (b > take_n) b = take_n; if (b < a + gap) b = a + gap; }
    if (a == trim_a && b == trim_b) return 1;   /* already at the edge */
    audio_lock();
    trim_a = a; trim_b = b;
    if (playing && !back && play_at < a) play_at = a;   /* playing stays inside the markers */
    if (playing && back && play_at > b - 1) play_at = b - 1;
    audio_unlock();
    take_id++;                         /* a different sample now: not on the card as it is */
    return 1;
}

/* ---------- playback ---------- */

/* from the top (the end, if it runs backwards), already at speed. Audio locked, or on its thread. */
static void roll(void)
{
    tape_v = target_v();
    play_at = back ? trim_b - 1 : trim_a;
    playing = 1; fading_out = 0; fade_left = FADE;
}

void catch_play_toggle(void)
{
    if (state != CATCH_TAKE || take_n <= 0 || print_state != PRINT_IDLE) return;
    audio_lock();
    if (playing && !fading_out) { fading_out = 1; fade_left = FADE; }
    else roll();
    audio_unlock();
}

void catch_fade_out(void)
{
    audio_lock();
    if (playing && !fading_out) { fading_out = 1; fade_left = FADE - fade_left; }   /* from wherever a fade-in had got to */
    audio_unlock();
}

void catch_play_start(void)
{
    if (state != CATCH_TAKE || take_n <= 0 || print_state != PRINT_IDLE) return;
    audio_lock();
    roll();
    audio_unlock();
}

void catch_stop_play(void)
{
    audio_lock();
    playing = 0; fading_out = 0;
    audio_unlock();
}

void catch_set_through(int on) { through = on ? 1 : 0; }
int  catch_through(void) { return through; }

void catch_fill(float *l, float *r, int n)
{
    int i = 0;
    if (print_state == PRINT_WAIT) {
        /* a moment for the levels to settle, and for what WARP was still doing to
         * the last sound to go (a warp that's held stays, so don't wait for ever) */
        if (print_wait >= rate / 4 && (!warp_busy() || print_wait >= rate * 3 / 2)) {
            roll();
            print_state = PRINT_TAKE;
        } else print_wait += n;
    }
    if (playing) {
        double pos = play_at;
        int a = trim_a, b = trim_b;
        float v = tape_v, want = target_v(), glide = 1.f / (0.07f * (float)rate);
        for (; i < n; i++) {
            if (v != want) {               /* a hand on the reel: it slides there, through a standstill if it turns round */
                v += (want - v) * glide;
                if (fabsf(want - v) < 0.0005f) v = want;
            }
            float left = v < 0.f ? (float)(pos - (a - 1)) : (float)(b - pos);   /* to the marker ahead */
            if (left <= 0.f) {
                if (v * want > 0.f || fading_out) { playing = 0; fading_out = 0; break; }
                v = 0.f;                   /* at the edge, but already turning round: go back in from here */
                pos = want < 0.f ? b - 1 : a;
                fade_left = FADE;
                left = (float)(b - a);
            }
            float g = 1.f;
            if (fade_left > 0) {
                g = fading_out ? (float)fade_left / FADE : 1.f - (float)fade_left / FADE;
                if (--fade_left == 0 && fading_out) { playing = 0; fading_out = 0; l[i] = r[i] = 0; i++; break; }
            }
            float tail = FADE * fabsf(v);  /* the far marker fades too */
            if (left < tail) g *= left / tail;
            l[i] = r[i] = take_at(pos, v) * g;
            pos += v;
        }
        play_at = pos;
        tape_v = v;
    }
    for (; i < n; i++) l[i] = r[i] = 0.f;
}
