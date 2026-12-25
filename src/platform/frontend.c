// SDL2 frontend: window, audio device, keyboard/gamepad/mouse input, frame pacing.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "cpu.h"
#include "platform.h"
#include "res/png.h"
#include "pacing.h"
#include "paths.h"
#include "hdfont.h"
#include "res/fsutil.h"
#include "savestate.h"
#include "ui/ui.h"

void run_frame(void);

static void pad_open(SDL_GameController **pads, int index) {
    if (!SDL_IsGameController(index)) return;
    SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(index);
    for (int i = 0; i < 4; i++)
        if (pads[i] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pads[i])) == id) return;
    for (int i = 0; i < 4; i++)
        if (!pads[i]) {
            pads[i] = SDL_GameControllerOpen(index);
            if (pads[i]) fprintf(stderr, "controller: %s\n", SDL_GameControllerName(pads[i]));
            return;
        }
}

static int save_state(const char *path) {
    fs_mkdir_p(paths_user());
    return state_save(path);
}

int frontend_run(const Options *o) {
    int scale = o->scale;
    uint32_t last_sram = sram_sum();
    char state_path[1200];
    snprintf(state_path, sizeof state_path, "%s/ogre.state", paths_user());
    // Keep reading gamepads while the window is unfocused (SDL drops their input otherwise).
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    SDL_Window *win = SDL_CreateWindow("Ogre Battle: The March of the Black Queen", SDL_WINDOWPOS_CENTERED,
                                       SDL_WINDOWPOS_CENTERED, 256 * scale, 224 * scale,
                                       SDL_WINDOW_RESIZABLE);
    SDL_Renderer *ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED);
    SDL_RenderSetLogicalSize(ren, 256, 224);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    SDL_Texture *tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, 256, 224);
    int hd_scale = 0;           // output scale of the HD texture (0 = no HD texture yet)
    uint32_t *hd_buf = NULL;
    SDL_AudioSpec want = {0}, have;
    want.freq = 32000; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 512;
    SDL_AudioDeviceID adev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (adev) SDL_PauseAudioDevice(adev, 0);
    // Map buttons by physical position (SNES B = bottom face button, A = right, ...),
    // so Nintendo-style pads don't get A/B swapped.
    SDL_SetHint("SDL_GAMECONTROLLER_USE_BUTTON_LABELS", "0");
    {
        // optional community mappings for unusual pads
        char p[2048];
        char *base = SDL_GetBasePath();
        snprintf(p, sizeof p, "%sgamecontrollerdb.txt", base ? base : "");
        if (base) SDL_free(base);
        if (SDL_GameControllerAddMappingsFromFile(p) < 0) SDL_GameControllerAddMappingsFromFile("gamecontrollerdb.txt");
    }
    SDL_GameController *pads[4] = {0};
    for (int i = 0; i < SDL_NumJoysticks(); i++) pad_open(pads, i);
    int prev_hot = 0;

    uint64_t freq = SDL_GetPerformanceFrequency();
    double frame_t = (double)freq / 60.0988;
    double next = (double)SDL_GetPerformanceCounter();
    int running = 1, fast = 0, fullscreen = 0;
    Pacing pace = {0};
    int was_paused = 0;
    uint32_t frame = 0;
    while (running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) running = 0;
            else if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_ESCAPE) running = 0;
            else if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_F11) {
                fullscreen ^= 1;
                SDL_SetWindowFullscreen(win, fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
            } else if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_F12) {
                char p[1300], name[64];
                snprintf(name, sizeof name, "ogre_shot_%06u.png", frame);
                paths_user_file(p, sizeof p, name);
                if (o->hd_font && hd_buf) write_png(p, hd_buf, 256 * hd_scale, 224 * hd_scale);
                else write_png(p, g_framebuf, 256, 224);
                fprintf(stderr, "screenshot -> %s\n", p);
            } else if (ev.type == SDL_KEYDOWN && !ev.key.repeat &&
                       (ev.key.keysym.sym == SDLK_F5 ||
                        (ev.key.keysym.sym == SDLK_s && (ev.key.keysym.mod & KMOD_CTRL)))) {
                osd_show(save_state(state_path) ? "STATE SAVED" : "STATE SAVE FAILED");
                fprintf(stderr, "save state -> %s\n", state_path);
            } else if (ev.type == SDL_KEYDOWN && !ev.key.repeat &&
                       (ev.key.keysym.sym == SDLK_F7 ||
                        (ev.key.keysym.sym == SDLK_l && (ev.key.keysym.mod & KMOD_CTRL)))) {
                osd_show(state_load(state_path) ? "STATE LOADED" : "NO STATE TO LOAD");
            } else if (ev.type == SDL_MOUSEMOTION) {
                // logical-size rendering gives us SNES screen coordinates directly
                ui_mouse_move(ev.motion.x, ev.motion.y);
            } else if (ev.type == SDL_KEYDOWN && !ev.key.repeat && ev.key.keysym.sym == SDLK_p) {
                pace_toggle_pause(&pace);
            } else if (ev.type == SDL_MOUSEBUTTONUP && (ev.button.button == SDL_BUTTON_X1 || ev.button.button == SDL_BUTTON_X2)) {
                pace_mouse_button(&pace, ev.button.button, 0);
            } else if (ev.type == SDL_MOUSEBUTTONDOWN && (ev.button.button == SDL_BUTTON_X1 || ev.button.button == SDL_BUTTON_X2)) {
                // back side button held = fast-forward, forward side button click = pause
                pace_mouse_button(&pace, ev.button.button, 1);
            } else if (ev.type == SDL_MOUSEBUTTONDOWN && !pace.paused &&
                       (ev.button.button == SDL_BUTTON_LEFT || ev.button.button == SDL_BUTTON_RIGHT ||
                        ev.button.button == SDL_BUTTON_MIDDLE)) {
                ui_mouse_move(ev.button.x, ev.button.y);
                ui_mouse_click(ev.button.x, ev.button.y,
                               ev.button.button == SDL_BUTTON_RIGHT    ? UI_CLICK_RIGHT
                               : ev.button.button == SDL_BUTTON_MIDDLE ? UI_CLICK_MIDDLE
                                                                       : UI_CLICK_LEFT);
            } else if (ev.type == SDL_MOUSEWHEEL) {
                int steps = ev.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -ev.wheel.y : ev.wheel.y;
                if (steps && !pace.paused) ui_mouse_wheel(steps);
            } else if (ev.type == SDL_CONTROLLERDEVICEADDED) {
                pad_open(pads, ev.cdevice.which);
            } else if (ev.type == SDL_CONTROLLERDEVICEREMOVED) {
                for (int i = 0; i < 4; i++)
                    if (pads[i] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pads[i])) == ev.cdevice.which) {
                        SDL_GameControllerClose(pads[i]);
                        pads[i] = NULL;
                    }
            }
        }
        const uint8_t *k = SDL_GetKeyboardState(NULL);
        fast = k[SDL_SCANCODE_TAB];
        uint16_t j = 0;
        if (k[SDL_SCANCODE_Z]) j |= 0x8000;      // B
        if (k[SDL_SCANCODE_A]) j |= 0x4000;      // Y
        if (k[SDL_SCANCODE_RSHIFT] || k[SDL_SCANCODE_BACKSPACE]) j |= 0x2000; // Select
        if (k[SDL_SCANCODE_RETURN]) j |= 0x1000; // Start
        if (k[SDL_SCANCODE_UP]) j |= 0x0800;
        if (k[SDL_SCANCODE_DOWN]) j |= 0x0400;
        if (k[SDL_SCANCODE_LEFT]) j |= 0x0200;
        if (k[SDL_SCANCODE_RIGHT]) j |= 0x0100;
        if (k[SDL_SCANCODE_X]) j |= 0x0080;      // A
        if (k[SDL_SCANCODE_S]) j |= 0x0040;      // X
        if (k[SDL_SCANCODE_Q]) j |= 0x0020;      // L
        if (k[SDL_SCANCODE_W]) j |= 0x0010;      // R
        int hot = 0;
        for (int pi = 0; pi < 4; pi++) {
            SDL_GameController *pad = pads[pi];
            if (!pad) continue;
            struct { SDL_GameControllerButton b; uint16_t m; } map[] = {
                {SDL_CONTROLLER_BUTTON_A, 0x8000}, {SDL_CONTROLLER_BUTTON_X, 0x4000},
                {SDL_CONTROLLER_BUTTON_BACK, 0x2000}, {SDL_CONTROLLER_BUTTON_START, 0x1000},
                {SDL_CONTROLLER_BUTTON_DPAD_UP, 0x0800}, {SDL_CONTROLLER_BUTTON_DPAD_DOWN, 0x0400},
                {SDL_CONTROLLER_BUTTON_DPAD_LEFT, 0x0200}, {SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 0x0100},
                {SDL_CONTROLLER_BUTTON_B, 0x0080}, {SDL_CONTROLLER_BUTTON_Y, 0x0040},
                {SDL_CONTROLLER_BUTTON_LEFTSHOULDER, 0x0020}, {SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, 0x0010}};
            int guide = SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_GUIDE);
            if (guide) {
                // hotkeys: Guide+LB load state, Guide+RB save state, Guide+Start fullscreen
                if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_LEFTSHOULDER)) hot |= 1;
                if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)) hot |= 2;
                if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_START)) hot |= 4;
                continue; // don't pass the combo through to the game
            }
            for (size_t i = 0; i < sizeof map / sizeof map[0]; i++)
                if (SDL_GameControllerGetButton(pad, map[i].b)) j |= map[i].m;
            if (SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 16000) j |= 0x0020;
            if (SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000) j |= 0x0010;
            if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_RIGHTSTICK)) fast = 1;
            int ax = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX);
            int ay = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY);
            if (ax < -16000) j |= 0x0200;
            if (ax > 16000) j |= 0x0100;
            if (ay < -16000) j |= 0x0800;
            if (ay > 16000) j |= 0x0400;
        }
        int pressed = hot & ~prev_hot;
        prev_hot = hot;
        if (pressed & 1) osd_show(state_load(state_path) ? "STATE LOADED" : "NO STATE TO LOAD");
        if (pressed & 2) osd_show(save_state(state_path) ? "STATE SAVED" : "STATE SAVE FAILED");
        if (pressed & 4) {
            fullscreen ^= 1;
            SDL_SetWindowFullscreen(win, fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
        }
        if ((j & 0x0c00) == 0x0c00) j &= ~0x0c00;
        if ((j & 0x0300) == 0x0300) j &= ~0x0300;
        fast = pace_fast(&pace, fast);
        if (pace.paused != was_paused) {
            was_paused = pace.paused;
            if (adev) {
                SDL_PauseAudioDevice(adev, pace.paused);
                if (pace.paused) SDL_ClearQueuedAudio(adev);
            }
            if (!pace.paused) osd_clear();
        }
        if (pace_runs_frame(&pace)) {
            g_joy[0] = j;
            run_frame();
            ui_end_frame();
            frame++;
            int16_t abuf[4096];
            int n = apu_take_samples(abuf, 2048);
            if (adev && !fast) {
                if (SDL_GetQueuedAudioSize(adev) < 32000 * 4 / 8) SDL_QueueAudio(adev, abuf, n * 4);
            }
        } else osd_show("PAUSED");   // refreshed each turn; drawn on the shown copy only, never in game state
        static uint32_t shown[256 * 224];
        memcpy(shown, g_framebuf, sizeof shown);
        ui_draw_overlay(shown);
        osd_draw(shown);
        if (o->hd_font) {
            // HD font: the picture is made at the output scale (whole multiples of 256x224 of the window)
            int ow, oh;
            SDL_GetRendererOutputSize(ren, &ow, &oh);
            int s = (ow + 128) / 256 < 1 ? 1 : (ow + 128) / 256 > 8 ? 8 : (ow + 128) / 256;
            if (s != hd_scale) {
                SDL_DestroyTexture(tex);
                free(hd_buf);
                hd_buf = malloc((size_t)256 * 224 * s * s * 4);
                tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, 256 * s, 224 * s);
                hd_scale = s;
            }
            hdfont_render(shown, s, hd_buf);
            SDL_UpdateTexture(tex, NULL, hd_buf, 256 * s * 4);
        } else {
            void *pix; int pitch;
            SDL_LockTexture(tex, NULL, &pix, &pitch);
            for (int y = 0; y < 224; y++) memcpy((uint8_t *)pix + y * pitch, shown + y * 256, 256 * 4);
            SDL_UnlockTexture(tex);
        }
        SDL_RenderClear(ren);
        SDL_RenderCopy(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren);
        if (pace_runs_frame(&pace) && (frame % 120) == 0) {
            uint32_t s = sram_sum();
            if (s != last_sram) { sram_save(); last_sram = s; }
        }
        if (!fast) {
            next += frame_t;
            double now = (double)SDL_GetPerformanceCounter();
            if (next > now) SDL_Delay((uint32_t)((next - now) * 1000.0 / freq));
            else if (now - next > frame_t * 4) next = now;
        } else next = (double)SDL_GetPerformanceCounter();
    }
    sram_save();
    SDL_Quit();
    return 0;
}
