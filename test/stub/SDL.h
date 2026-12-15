/* Just enough of SDL for catchtest to build catch.c without SDL: no devices,
 * and "threads" that run straight away. With STUB_APP, enough for presstest to
 * build main.c as well, with a clock and a pretend adapter mic that it controls. */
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
#ifdef STUB_APP
extern double stub_clock;                                  /* seconds */
extern void (*stub_mic)(void *, Uint8 *, int);             /* the open mic's callback */
static inline int SDL_GetNumAudioDevices(int c) { return c ? 1 : 0; }
static inline const char *SDL_GetAudioDeviceName(int i, int c) { (void)i; (void)c; return "USB Audio Device, USB Audio"; }
static inline SDL_AudioDeviceID SDL_OpenAudioDevice(const char *n, int c, const SDL_AudioSpec *w, SDL_AudioSpec *h, int a) { (void)n; (void)c; (void)a; if (h) *h = *w; stub_mic = w->callback; return 2; }
static inline void SDL_PauseAudioDevice(SDL_AudioDeviceID d, int p) { (void)d; (void)p; }
static inline void SDL_CloseAudioDevice(SDL_AudioDeviceID d) { (void)d; stub_mic = 0; }
#else
static inline int SDL_GetNumAudioDevices(int c) { (void)c; return 0; }
static inline const char *SDL_GetAudioDeviceName(int i, int c) { (void)i; (void)c; return 0; }
static inline SDL_AudioDeviceID SDL_OpenAudioDevice(const char *n, int c, const SDL_AudioSpec *w, SDL_AudioSpec *h, int a) { (void)n; (void)c; (void)w; (void)h; (void)a; return 0; }
static inline void SDL_PauseAudioDevice(SDL_AudioDeviceID d, int p) { (void)d; (void)p; }
static inline void SDL_CloseAudioDevice(SDL_AudioDeviceID d) { (void)d; }
#endif
static inline void SDL_LockAudioDevice(SDL_AudioDeviceID d) { (void)d; }
static inline void SDL_UnlockAudioDevice(SDL_AudioDeviceID d) { (void)d; }
static inline const char *SDL_GetError(void) { return "stub"; }
static inline SDL_Thread *SDL_CreateThread(int (*f)(void *), const char *n, void *u) { (void)f; (void)n; (void)u; return 0; }
static inline void SDL_WaitThread(SDL_Thread *t, int *r) { (void)t; (void)r; }
#ifdef STUB_APP
typedef uint64_t Uint64; typedef int32_t SDL_Keycode;
typedef struct SDL_Window SDL_Window; typedef struct SDL_Renderer SDL_Renderer; typedef struct SDL_Texture SDL_Texture;
typedef struct SDL_GameController SDL_GameController; typedef struct SDL_Joystick SDL_Joystick;
typedef struct { int x, y, w, h; } SDL_Rect;
typedef struct {
    Uint32 type;
    struct { struct { SDL_Keycode sym; } keysym; int repeat; } key;
    struct { int button, which; } cbutton, jbutton; struct { int hat, value; } jhat;
    struct { int axis; Sint16 value; } caxis, jaxis; struct { int which; } cdevice, jdevice;
    struct { int which, iscapture; } adevice;
} SDL_Event;
enum { SDL_QUIT = 1, SDL_KEYDOWN, SDL_KEYUP, SDL_CONTROLLERBUTTONDOWN, SDL_CONTROLLERBUTTONUP, SDL_CONTROLLERAXISMOTION,
       SDL_CONTROLLERDEVICEADDED, SDL_JOYBUTTONDOWN, SDL_JOYBUTTONUP, SDL_JOYHATMOTION, SDL_JOYAXISMOTION, SDL_JOYDEVICEADDED,
       SDL_AUDIODEVICEADDED, SDL_AUDIODEVICEREMOVED };
enum { SDLK_RETURN = 13, SDLK_ESCAPE = 27, SDLK_BACKSPACE = 8, SDLK_1 = '1', SDLK_2 = '2', SDLK_a = 'a', SDLK_m = 'm', SDLK_q = 'q',
       SDLK_s = 's', SDLK_w = 'w', SDLK_x = 'x', SDLK_z = 'z', SDLK_UP = 1000, SDLK_DOWN, SDLK_LEFT, SDLK_RIGHT };
enum { SDL_CONTROLLER_BUTTON_A, SDL_CONTROLLER_BUTTON_B, SDL_CONTROLLER_BUTTON_X, SDL_CONTROLLER_BUTTON_Y, SDL_CONTROLLER_BUTTON_BACK,
       SDL_CONTROLLER_BUTTON_GUIDE, SDL_CONTROLLER_BUTTON_START, SDL_CONTROLLER_BUTTON_LEFTSTICK, SDL_CONTROLLER_BUTTON_RIGHTSTICK,
       SDL_CONTROLLER_BUTTON_LEFTSHOULDER, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, SDL_CONTROLLER_BUTTON_DPAD_UP,
       SDL_CONTROLLER_BUTTON_DPAD_DOWN, SDL_CONTROLLER_BUTTON_DPAD_LEFT, SDL_CONTROLLER_BUTTON_DPAD_RIGHT };
enum { SDL_CONTROLLER_AXIS_LEFTX, SDL_CONTROLLER_AXIS_LEFTY, SDL_CONTROLLER_AXIS_RIGHTX, SDL_CONTROLLER_AXIS_RIGHTY,
       SDL_CONTROLLER_AXIS_TRIGGERLEFT, SDL_CONTROLLER_AXIS_TRIGGERRIGHT };
enum { SDL_HAT_UP = 1, SDL_HAT_RIGHT = 2, SDL_HAT_DOWN = 4, SDL_HAT_LEFT = 8 };
enum { SDL_INIT_VIDEO = 1, SDL_INIT_AUDIO = 2, SDL_INIT_GAMECONTROLLER = 4, SDL_INIT_JOYSTICK = 8 };
enum { SDL_WINDOWPOS_UNDEFINED, SDL_WINDOW_FULLSCREEN_DESKTOP, SDL_DISABLE = 0, SDL_RENDERER_ACCELERATED = 1, SDL_RENDERER_PRESENTVSYNC = 2,
       SDL_RENDERER_SOFTWARE = 4, SDL_PIXELFORMAT_ARGB8888 = 1, SDL_TEXTUREACCESS_STREAMING = 1, SDL_TEXTUREACCESS_TARGET = 2,
       SDL_ScaleModeNearest = 0, SDL_ScaleModeLinear = 1 };
#define SDL_HINT_RENDER_SCALE_QUALITY "q"
static inline Uint64 SDL_GetPerformanceCounter(void) { return (Uint64)(stub_clock * 1e6); }
static inline Uint64 SDL_GetPerformanceFrequency(void) { return 1000000; }
static inline void SDL_Delay(Uint32 ms) { stub_clock += ms / 1000.0; }
/* the rest only has to build: presstest presses buttons, it doesn't open a window */
#define SDL_Init(f) (0)
#define SDL_Quit() ((void)0)
#define SDL_GameControllerAddMappingsFromFile(f) ((void)0)
#define SDL_CreateWindow(t, x, y, w, h, f) ((SDL_Window *)0)
#define SDL_DestroyWindow(w) ((void)0)
#define SDL_ShowCursor(x) ((void)0)
#define SDL_CreateRenderer(w, i, f) ((SDL_Renderer *)0)
#define SDL_DestroyRenderer(r) ((void)0)
#define SDL_SetHint(a, b) ((void)0)
#define SDL_CreateTexture(r, f, a, w, h) ((SDL_Texture *)0)
#define SDL_DestroyTexture(t) ((void)0)
#define SDL_SetTextureScaleMode(t, m) ((void)0)
#define SDL_UpdateTexture(t, r, p, n) ((void)0)
#define SDL_GetRendererOutputSize(r, w, h) (*(w) = 1024, *(h) = 768)
#define SDL_RenderTargetSupported(r) (0)
#define SDL_SetRenderTarget(r, t) (0)
#define SDL_RenderCopy(r, t, a, b) ((void)(b))
#define SDL_SetRenderDrawColor(r, a, b, c, d) ((void)0)
#define SDL_RenderClear(r) ((void)0)
#define SDL_RenderPresent(r) ((void)0)
#define SDL_PollEvent(e) ((void)(e), 0)
#define SDL_NumJoysticks() (0)
#define SDL_IsGameController(i) (0)
#define SDL_GameControllerOpen(i) ((SDL_GameController *)0)
#define SDL_GameControllerClose(p) ((void)0)
#define SDL_JoystickOpen(i) ((SDL_Joystick *)0)
#define SDL_JoystickClose(j) ((void)0)
#define SDL_JoystickNameForIndex(i) ("")
#define SDL_JoystickName(j) ("")
#define SDL_JoystickNumAxes(j) (0)
#define SDL_JoystickNumButtons(j) (0)
#define SDL_JoystickNumHats(j) (0)
#define SDL_JoystickUpdate() ((void)0)
#define SDL_JoystickGetAxis(j, a) ((Sint16)0)
#define SDL_JoystickGetAxisInitialState(j, a, v) (*(v) = 0, 0)
#endif
#endif
