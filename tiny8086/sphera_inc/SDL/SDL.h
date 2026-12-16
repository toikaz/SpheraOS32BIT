#ifndef _SPHERA_SDL_H
#define _SPHERA_SDL_H
#include <stdint.h>

typedef uint8_t  Uint8;
typedef int8_t   Sint8;
typedef uint16_t Uint16;
typedef int16_t  Sint16;
typedef uint32_t Uint32;
typedef int32_t  Sint32;

#define SDL_INIT_TIMER      0x00000001
#define SDL_INIT_AUDIO      0x00000010
#define SDL_INIT_VIDEO      0x00000020
#define SDL_INIT_EVERYTHING 0x0000FFFF

#define SDL_SWSURFACE 0x00000000
#define SDL_HWSURFACE 0x00000001
#define SDL_ASYNCBLIT 0x00000004
#define SDL_ANYFORMAT 0x10000000
#define SDL_DOUBLEBUF 0x40000000
#define SDL_RESIZABLE 0x00000010

#define SDL_NOEVENT  0
#define SDL_KEYDOWN  2
#define SDL_KEYUP    3
#define SDL_QUIT     12

#define SDL_RELEASED 0
#define SDL_PRESSED  1

#define AUDIO_U8     0x0008
#define AUDIO_S8     0x8008
#define AUDIO_U16LSB 0x0010
#define AUDIO_S16LSB 0x8010
#define AUDIO_U16SYS AUDIO_U16LSB
#define AUDIO_S16SYS AUDIO_S16LSB

enum {
    SDLK_UNKNOWN   = 0,
    SDLK_BACKSPACE = 8,
    SDLK_TAB       = 9,
    SDLK_RETURN    = 13,
    SDLK_ESCAPE    = 27,
    SDLK_SPACE     = 32,
    SDLK_DELETE    = 127,
    SDLK_UP        = 273,
    SDLK_DOWN      = 274,
    SDLK_RIGHT     = 275,
    SDLK_LEFT      = 276,
    SDLK_INSERT    = 277,
    SDLK_HOME      = 278,
    SDLK_END       = 279,
    SDLK_PAGEUP    = 280,
    SDLK_PAGEDOWN  = 281,
    SDLK_F1        = 282,
    SDLK_F2        = 283,
    SDLK_F3        = 284,
    SDLK_F4        = 285,
    SDLK_F5        = 286,
    SDLK_F6        = 287,
    SDLK_F7        = 288,
    SDLK_F8        = 289,
    SDLK_F9        = 290,
    SDLK_F10       = 291,
    SDLK_F11       = 292,
    SDLK_F12       = 293,
    SDLK_NUMLOCK   = 300,
    SDLK_CAPSLOCK  = 301,
    SDLK_SCROLLOCK = 302,
    SDLK_RSHIFT    = 303,
    SDLK_LSHIFT    = 304,
    SDLK_RCTRL     = 305,
    SDLK_LCTRL     = 306,
    SDLK_RALT      = 307,
    SDLK_LALT      = 308
};

#define KMOD_NONE   0x0000
#define KMOD_LSHIFT 0x0001
#define KMOD_RSHIFT 0x0002
#define KMOD_SHIFT  (KMOD_LSHIFT | KMOD_RSHIFT)
#define KMOD_LCTRL  0x0040
#define KMOD_RCTRL  0x0080
#define KMOD_CTRL   (KMOD_LCTRL | KMOD_RCTRL)
#define KMOD_LALT   0x0100
#define KMOD_RALT   0x0200
#define KMOD_ALT    (KMOD_LALT | KMOD_RALT)

typedef struct {
    Uint32 flags;
    Uint8  BitsPerPixel;
    Uint8  BytesPerPixel;
    Uint32 Rmask, Gmask, Bmask, Amask;
} SDL_PixelFormat;

typedef struct {
    Uint32 flags;
    SDL_PixelFormat *format;
    int w, h;
    Uint16 pitch;
    void *pixels;
} SDL_Surface;

typedef struct {
    Sint16 x, y;
    Uint16 w, h;
} SDL_Rect;

typedef struct {
    Uint8  scancode;
    int    sym;
    Uint16 mod;
    Uint16 unicode;
} SDL_keysym;

typedef struct {
    Uint8 type;
    Uint8 which;
    Uint8 state;
    SDL_keysym keysym;
} SDL_KeyboardEvent;

typedef struct {
    Uint8 type;
} SDL_QuitEvent;

typedef union {
    Uint8 type;
    SDL_KeyboardEvent key;
    SDL_QuitEvent quit;
    Uint8 padding[64];
} SDL_Event;

typedef struct {
    int    freq;
    Uint16 format;
    Uint8  channels;
    Uint8  silence;
    Uint16 samples;
    Uint16 padding;
    Uint32 size;
    void (*callback)(void *userdata, Uint8 *stream, int len);
    void *userdata;
} SDL_AudioSpec;

int SDL_Init(Uint32 flags);
int SDL_InitSubSystem(Uint32 flags);
void SDL_QuitSubSystem(Uint32 flags);
void SDL_Quit(void);
SDL_Surface *SDL_SetVideoMode(int width, int height, int bpp, Uint32 flags);
void SDL_WM_SetCaption(const char *title, const char *icon);
int SDL_EnableUNICODE(int enable);
int SDL_EnableKeyRepeat(int delay, int interval);
int SDL_LockSurface(SDL_Surface *surface);
void SDL_UnlockSurface(SDL_Surface *surface);
int SDL_Flip(SDL_Surface *surface);
void SDL_UpdateRect(SDL_Surface *surface, Sint32 x, Sint32 y, Uint32 w, Uint32 h);
void SDL_PumpEvents(void);
int SDL_PollEvent(SDL_Event *event);
Uint8 *SDL_GetKeyState(int *numkeys);
void SDL_Delay(Uint32 ms);
Uint32 SDL_GetTicks(void);
int SDL_OpenAudio(SDL_AudioSpec *desired, SDL_AudioSpec *obtained);
void SDL_PauseAudio(int pause_on);
void SDL_LockAudio(void);
void SDL_UnlockAudio(void);
void SDL_CloseAudio(void);
#endif
