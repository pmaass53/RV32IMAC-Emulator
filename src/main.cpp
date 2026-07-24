#include <chrono>
#include <cstdint>
#include <iostream>
#include <fstream>
#include <vector>

#include <termios.h>
#include <unistd.h>
#include <stdlib.h>
#include <thread>
#include <atomic>

#include "include/device/clint.hpp"
#include "include/device/plic.hpp"
#include "include/device/uart.hpp"
#include "include/core/ram.hpp"
#include "include/device/framebuffer.hpp"
#include "include/device/virtio-keyboard.hpp"
#include "include/device/virtio-block.hpp"

#include "include/core/bus.hpp"
#include "include/core/cpu.hpp"

#define RAM_START 0x80000000
#define DISK_IMAGE_PATH "/home/pmaass/emulator/buildroot/output/images/rootfs.ext2"

#define REGISTER_A0 10
#define REGISTER_A1 11

CLINT clint;
PLIC plic;
UART uart(&plic);
RAM ram;
Framebuffer fb;
VirtIO_Keyboard keyboard(&plic, &ram);
VirtIO_Block block(&plic, &ram, DISK_IMAGE_PATH);

Bus bus(&clint, &plic, &uart, &ram, &fb, &keyboard, &block);
CPU cpu(&bus, RAM_START);

constexpr uint32_t DTB_LOAD_OFFSET = 0x07F00000;
std::atomic<bool> is_running{false};
struct termios orig_termios;

void cpu_worker() {
    uint64_t local_cycle = 0;
    while (is_running) {
        cpu.tick();
        local_cycle++;

        if (local_cycle % 10 == 0) {
            bus.clint->tick();
        }
        if (local_cycle % 1000 == 0) {
            char c;
            if (read(STDIN_FILENO, &c, 1) == 1) {
                uart.rx_push(c);
            }
        }
    }
}
// Initialization/Loading functions
void load(uint8_t *buffer, int size, int offset) {
    bus.ram->load(buffer, size, offset);
}
bool load_dtb(const char* dtb_path) {
    std::ifstream dtb_file(dtb_path, std::ios::binary | std::ios::ate);
    if (!dtb_file.is_open()) {
        std::cerr << "Warning: Could not open DTB file: " << dtb_path << std::endl;
        return false;
    }
    std::streamsize dtb_size = dtb_file.tellg();
    dtb_file.seekg(0, std::ios::beg);
    std::vector<uint8_t> dtb_buf(dtb_size);
    if (!dtb_file.read(reinterpret_cast<char*>(dtb_buf.data()), dtb_size)) {
        std::cerr << "Warning: Failed to read DTB file." << std::endl;
        return false;
    }
    if (dtb_size < 4 || dtb_buf[0] != 0xD0 || dtb_buf[1] != 0x0D ||
        dtb_buf[2] != 0xFE || dtb_buf[3] != 0xED) {
        std::cerr << "Warning: File does not look like a valid DTB (bad magic)." << std::endl;
        return false;
    }
    bus.ram->load(dtb_buf.data(), dtb_size, DTB_LOAD_OFFSET);
    std::cout << "Loaded DTB (" << dtb_size << " bytes) at 0x" << std::hex << (0x80000000 + DTB_LOAD_OFFSET) << std::dec << std::endl;
    return true;
}
void init(const char* dtb_path) {
    cpu.reset(0x80000000);
    // initialize CPU registers
    // a0 (hartid) = 0
    cpu.reg_file[REGISTER_A0] = 0;
    // a1 = DTB address in RAM
    if (dtb_path && load_dtb(dtb_path)) {
        cpu.reg_file[REGISTER_A1] = 0x80000000 + DTB_LOAD_OFFSET;
    } else {
        std::cerr << "Warning: Running without DTB." << std::endl;
        cpu.reg_file[REGISTER_A1] = 0;
    }
    // initialize framebuffer
    if (!bus.framebuffer->init_ui()) {
        std::cerr << "Fatal Error: Failed to initialize SDL Framebuffer subsystem." << std::endl;
        exit(1);
    }
    // bind keyboard events to SDL window
    fb.set_key_event_callback([](uint16_t code, uint32_t value) {
        keyboard.push_key_event(code, value);
    });
    // begin execution
    is_running = true;
    printf("Starting CPU...\n");
}
// Termios functions
void disable_raw_terminal() {
    tcsetattr(STDIN_FILENO, TCSANOW, &orig_termios);
}
void enable_raw_terminal() {
    tcgetattr(STDIN_FILENO, &orig_termios);
    atexit(disable_raw_terminal);
    struct termios raw = orig_termios;
    raw.c_lflag &= ~(ECHO | ICANON | IEXTEN);
    raw.c_cc[VMIN] = 0;
    raw.c_cc[VTIME] = 0;
    tcsetattr(STDIN_FILENO, TCSANOW, &raw);
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "Usage: " << argv[0] << " <path_to_rom.bin> [path_to_dtb]" << std::endl;
        return 1;
    }
    // load ROM/DTB
    const char* rom_path = argv[1];
    const char* dtb_path = (argc >= 3) ? argv[2] : nullptr;
    std::ifstream file(rom_path, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
        std::cerr << "Error: Could not open file " << rom_path << std::endl;
        return 1;
    }
    std::streamsize size = file.tellg();
    file.seekg(0, std::ios::beg);
    std::vector<uint8_t> buffer(size);
    if (!file.read(reinterpret_cast<char*>(buffer.data()), size)) {
        std::cerr << "Error: Failed to read file contents." << std::endl;
        return 1;
    }
    std::cout << "Loading " << size << " bytes from " << rom_path << "..." << std::endl;
    load(buffer.data(), size, 0);
    // initialize CPU & terminal
    init(dtb_path);
    enable_raw_terminal();
    std::setvbuf(stdout, NULL, _IONBF, 0);
    // spawn worker thread
    std::thread cpu_thread(cpu_worker);
    // begin rendering thread
    while (is_running) {
        bus.framebuffer->update_screen();
        // Target ~60 FPS
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
    // await other thread before exiting
    if (cpu_thread.joinable()) {
        cpu_thread.join();
    }
    return 0;
}
