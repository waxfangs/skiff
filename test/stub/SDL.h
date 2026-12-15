/* Just enough of SDL for catchtest to build catch.c without SDL: no devices,
 * and "threads" that run straight away. */
#ifndef STUB_SDL_H
#define STUB_SDL_H
#include <stdint.h>
#include <string.h>
typedef uint8_t Uint8; typedef uint16_t Uint16; typedef int16_t Sint16; typedef uint32_t Uint32;
typedef Uint32 SDL_AudioDeviceID;
typedef struct { int freq; Uint16 format; Uint8 channels; Uint16 samples; void (*callback)(void *, Uint8 *, int); } SDL_AudioSpec;
typedef struct SDL_Thread SDL_Thread;
#define SDL_zero(x) memset(&(x), 0, sizeof(x))
#define AUDIO_S16SYS 1
#define AUDIO_F32SYS 2
static inline int SDL_GetNumAudioDevices(int c) { (void)c; return 0; }
static inline const char *SDL_GetAudioDeviceName(int i, int c) { (void)i; (void)c; return 0; }
static inline SDL_AudioDeviceID SDL_OpenAudioDevice(const char *n, int c, const SDL_AudioSpec *w, SDL_AudioSpec *h, int a) { (void)n; (void)c; (void)w; (void)h; (void)a; return 0; }
static inline void SDL_PauseAudioDevice(SDL_AudioDeviceID d, int p) { (void)d; (void)p; }
static inline void SDL_CloseAudioDevice(SDL_AudioDeviceID d) { (void)d; }
static inline void SDL_LockAudioDevice(SDL_AudioDeviceID d) { (void)d; }
static inline void SDL_UnlockAudioDevice(SDL_AudioDeviceID d) { (void)d; }
static inline const char *SDL_GetError(void) { return "stub"; }
static inline SDL_Thread *SDL_CreateThread(int (*f)(void *), const char *n, void *u) { (void)f; (void)n; (void)u; return 0; }
static inline void SDL_WaitThread(SDL_Thread *t, int *r) { (void)t; (void)r; }
#endif
