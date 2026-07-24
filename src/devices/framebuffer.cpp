#include "include/device/framebuffer.hpp"

#include <cstdint>
#include <vector>
#include <cstring>
#include <functional>
#include <mutex>

#include <SDL2/SDL.h>
#include <SDL2/SDL_scancode.h>
#include <linux/input.h>


void Framebuffer::set_key_event_callback(std::function<void(uint16_t, uint32_t)> cb) {
    key_event_callback = cb;
}
bool Framebuffer::init_ui() {
    if (SDL_Init(SDL_INIT_VIDEO) < 0) return false;
    window = SDL_CreateWindow("RISC-V Emulator Display", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, WIDTH, HEIGHT, SDL_WINDOW_SHOWN);
    if (!window) return false;
    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer) return false;
    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, WIDTH, HEIGHT);
    return texture != nullptr;
}
uint32_t Framebuffer::read_vram(uint32_t offset) {
    if (offset + 3 >= VRAM_SIZE) return 0;
    uint32_t val;
    std::memcpy(&val, &back_buffer[offset], sizeof(uint32_t));
    return val;
}
void Framebuffer::write_vram(uint32_t offset, uint32_t val, uint8_t width_bytes) {
    if (offset + width_bytes > VRAM_SIZE) return;
    if (width_bytes == 4) {
        std::memcpy(&back_buffer[offset], &val, 4);
    } else if (width_bytes == 2) {
        std::memcpy(&back_buffer[offset], &val, 2);
    } else if (width_bytes == 1) {
        back_buffer[offset] = static_cast<uint8_t>(val);
    } else {
        return;
    }

    uint32_t start_row = offset / (WIDTH * BPP);
    uint32_t end_row = (offset + width_bytes - 1) / (WIDTH * BPP);

    if (start_row < dirty_min_y) dirty_min_y = start_row;
    if (end_row > dirty_max_y) dirty_max_y = end_row;
    is_dirty = true;
}
void Framebuffer::sync_buffers() {
    std::lock_guard<std::mutex> lock(buffer_mutex);
    if (!is_dirty) return;

    // snapshot dirty regions and clone the memory frame safely
    std::copy(back_buffer.begin(), back_buffer.end(), front_buffer.begin());
    
    ui_is_dirty = is_dirty;
    ui_min_y = dirty_min_y;
    ui_max_y = dirty_max_y;

    // Clear CPU tracking markers immediately
    is_dirty = false;
    dirty_min_y = HEIGHT;
    dirty_max_y = 0;
}
void Framebuffer::update_screen() {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_QUIT) {
            exit(0);
        }
        if (event.type == SDL_KEYDOWN || event.type == SDL_KEYUP) {
            if (key_event_callback) {
                uint16_t linux_code = translate_sdl_to_linux(event.key.keysym.scancode);
                uint32_t press_value = (event.type == SDL_KEYDOWN) ? 1 : 0;
                
                if (linux_code != 0) {
                    key_event_callback(linux_code, press_value);
                }
            }
        }
    }
    sync_buffers();

    if (!ui_is_dirty) return;
    
    SDL_Rect rect;
    rect.x = 0;
    rect.y = static_cast<int>(ui_min_y);
    rect.w = WIDTH;
    rect.h = static_cast<int>((ui_max_y - ui_min_y) + 1);
    uint32_t byte_offset = ui_min_y * WIDTH * BPP;
    
    // draw from front buffer
    SDL_UpdateTexture(texture, &rect, &front_buffer[byte_offset], WIDTH * BPP);
    SDL_RenderClear(renderer);
    SDL_RenderCopy(renderer, texture, nullptr, nullptr);
    SDL_RenderPresent(renderer);

    ui_is_dirty = false;
}
uint16_t Framebuffer::translate_sdl_to_linux(SDL_Scancode scancode) {
    switch (scancode) {
        case SDL_SCANCODE_A: return KEY_A;
        case SDL_SCANCODE_B: return KEY_B;
        case SDL_SCANCODE_C: return KEY_C;
        case SDL_SCANCODE_D: return KEY_D;
        case SDL_SCANCODE_E: return KEY_E;
        case SDL_SCANCODE_F: return KEY_F;
        case SDL_SCANCODE_G: return KEY_G;
        case SDL_SCANCODE_H: return KEY_H;
        case SDL_SCANCODE_I: return KEY_I;
        case SDL_SCANCODE_J: return KEY_J;
        case SDL_SCANCODE_K: return KEY_K;
        case SDL_SCANCODE_L: return KEY_L;
        case SDL_SCANCODE_M: return KEY_M;
        case SDL_SCANCODE_N: return KEY_N;
        case SDL_SCANCODE_O: return KEY_O;
        case SDL_SCANCODE_P: return KEY_P;
        case SDL_SCANCODE_Q: return KEY_Q;
        case SDL_SCANCODE_R: return KEY_R;
        case SDL_SCANCODE_S: return KEY_S;
        case SDL_SCANCODE_T: return KEY_T;
        case SDL_SCANCODE_U: return KEY_U;
        case SDL_SCANCODE_V: return KEY_V;
        case SDL_SCANCODE_W: return KEY_W;
        case SDL_SCANCODE_X: return KEY_X;
        case SDL_SCANCODE_Y: return KEY_Y;
        case SDL_SCANCODE_Z: return KEY_Z;

        case SDL_SCANCODE_1: return KEY_1;
        case SDL_SCANCODE_2: return KEY_2;
        case SDL_SCANCODE_3: return KEY_3;
        case SDL_SCANCODE_4: return KEY_4;
        case SDL_SCANCODE_5: return KEY_5;
        case SDL_SCANCODE_6: return KEY_6;
        case SDL_SCANCODE_7: return KEY_7;
        case SDL_SCANCODE_8: return KEY_8;
        case SDL_SCANCODE_9: return KEY_9;
        case SDL_SCANCODE_0: return KEY_0;

        case SDL_SCANCODE_RETURN: return KEY_ENTER;
        case SDL_SCANCODE_ESCAPE: return KEY_ESC;
        case SDL_SCANCODE_BACKSPACE: return KEY_BACKSPACE;
        case SDL_SCANCODE_TAB: return KEY_TAB;
        case SDL_SCANCODE_SPACE: return KEY_SPACE;
        case SDL_SCANCODE_CAPSLOCK: return KEY_CAPSLOCK;

        case SDL_SCANCODE_F1: return KEY_F1;
        case SDL_SCANCODE_F2: return KEY_F2;
        case SDL_SCANCODE_F3: return KEY_F3;
        case SDL_SCANCODE_F4: return KEY_F4;
        case SDL_SCANCODE_F5: return KEY_F5;
        case SDL_SCANCODE_F6: return KEY_F6;
        case SDL_SCANCODE_F7: return KEY_F7;
        case SDL_SCANCODE_F8: return KEY_F8;
        case SDL_SCANCODE_F9: return KEY_F9;
        case SDL_SCANCODE_F10: return KEY_F10;
        case SDL_SCANCODE_F11: return KEY_F11;
        case SDL_SCANCODE_F12: return KEY_F12;

        case SDL_SCANCODE_LCTRL: return KEY_LEFTCTRL;
        case SDL_SCANCODE_LSHIFT: return KEY_LEFTSHIFT;
        case SDL_SCANCODE_LALT: return KEY_LEFTALT;
        case SDL_SCANCODE_LGUI: return KEY_LEFTMETA;
        case SDL_SCANCODE_RCTRL: return KEY_RIGHTCTRL;
        case SDL_SCANCODE_RSHIFT: return KEY_RIGHTSHIFT;
        case SDL_SCANCODE_RALT: return KEY_RIGHTALT;
        case SDL_SCANCODE_RGUI: return KEY_RIGHTMETA;

        case SDL_SCANCODE_UP: return KEY_UP;
        case SDL_SCANCODE_DOWN: return KEY_DOWN;
        case SDL_SCANCODE_LEFT: return KEY_LEFT;
        case SDL_SCANCODE_RIGHT: return KEY_RIGHT;
        case SDL_SCANCODE_INSERT: return KEY_INSERT;
        case SDL_SCANCODE_DELETE: return KEY_DELETE;
        case SDL_SCANCODE_HOME: return KEY_HOME;
        case SDL_SCANCODE_END: return KEY_END;
        case SDL_SCANCODE_PAGEUP: return KEY_PAGEUP;
        case SDL_SCANCODE_PAGEDOWN: return KEY_PAGEDOWN;

        case SDL_SCANCODE_MINUS: return KEY_MINUS;
        case SDL_SCANCODE_EQUALS: return KEY_EQUAL;
        case SDL_SCANCODE_LEFTBRACKET: return KEY_LEFTBRACE;
        case SDL_SCANCODE_RIGHTBRACKET: return KEY_RIGHTBRACE;
        case SDL_SCANCODE_SEMICOLON: return KEY_SEMICOLON;
        case SDL_SCANCODE_APOSTROPHE: return KEY_APOSTROPHE;
        case SDL_SCANCODE_GRAVE: return KEY_GRAVE;
        case SDL_SCANCODE_BACKSLASH: return KEY_BACKSLASH;
        case SDL_SCANCODE_COMMA: return KEY_COMMA;
        case SDL_SCANCODE_PERIOD: return KEY_DOT;
        case SDL_SCANCODE_SLASH: return KEY_SLASH;

        case SDL_SCANCODE_PRINTSCREEN: return KEY_SYSRQ;
        case SDL_SCANCODE_SCROLLLOCK: return KEY_SCROLLLOCK;
        case SDL_SCANCODE_PAUSE: return KEY_PAUSE;

        case SDL_SCANCODE_NUMLOCKCLEAR: return KEY_NUMLOCK;
        case SDL_SCANCODE_KP_DIVIDE: return KEY_KPSLASH;
        case SDL_SCANCODE_KP_MULTIPLY: return KEY_KPASTERISK;
        case SDL_SCANCODE_KP_MINUS: return KEY_KPMINUS;
        case SDL_SCANCODE_KP_PLUS: return KEY_KPPLUS;
        case SDL_SCANCODE_KP_ENTER: return KEY_KPENTER;
        case SDL_SCANCODE_KP_1: return KEY_KP1;
        case SDL_SCANCODE_KP_2: return KEY_KP2;
        case SDL_SCANCODE_KP_3: return KEY_KP3;
        case SDL_SCANCODE_KP_4: return KEY_KP4;
        case SDL_SCANCODE_KP_5: return KEY_KP5;
        case SDL_SCANCODE_KP_6: return KEY_KP6;
        case SDL_SCANCODE_KP_7: return KEY_KP7;
        case SDL_SCANCODE_KP_8: return KEY_KP8;
        case SDL_SCANCODE_KP_9: return KEY_KP9;
        case SDL_SCANCODE_KP_0: return KEY_KP0;
        case SDL_SCANCODE_KP_PERIOD: return KEY_KPDOT;

        default: return KEY_RESERVED; 
    }
}