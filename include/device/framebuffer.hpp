#ifndef FRAMEBUFFER_HPP
#define FRAMEBUFFER_HPP

#include <cstdint>
#include <vector>
#include <functional>
#include <mutex>

#include <SDL2/SDL.h>
#include <SDL2/SDL_scancode.h>
#include <linux/input.h>

class Framebuffer {
public:
    static constexpr uint32_t WIDTH = 640;
    static constexpr uint32_t HEIGHT = 480;
    static constexpr uint32_t BPP = 4; 
    static constexpr uint32_t VRAM_SIZE = WIDTH * HEIGHT * BPP;

private:
    std::vector<uint8_t> back_buffer;
    std::vector<uint8_t> front_buffer;
    
    std::mutex buffer_mutex;

    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    SDL_Texture* texture = nullptr;
    
    bool is_dirty = false;
    uint32_t dirty_min_y = HEIGHT;
    uint32_t dirty_max_y = 0;

    bool ui_is_dirty = false;
    uint32_t ui_min_y = HEIGHT;
    uint32_t ui_max_y = 0;

    std::function<void(uint16_t, uint32_t)> key_event_callback = nullptr;

public:
    Framebuffer() {
        back_buffer.resize(VRAM_SIZE, 0); 
        front_buffer.resize(VRAM_SIZE, 0); 
    }
    ~Framebuffer() {
        if (texture) SDL_DestroyTexture(texture);
        if (renderer) SDL_DestroyRenderer(renderer);
        if (window) SDL_DestroyWindow(window);
        SDL_Quit();
    }

    void set_key_event_callback(std::function<void(uint16_t, uint32_t)> cb);
    bool init_ui();
    uint32_t read_vram(uint32_t offset);
    void write_vram(uint32_t offset, uint32_t val, uint8_t width_bytes);
    void sync_buffers();
    void update_screen();

private:
    uint16_t translate_sdl_to_linux(SDL_Scancode scancode);
};

#endif