#pragma once

#ifndef BUS_HPP
#define BUS_HPP

#include <cstdint>

#include "include/core/ram.hpp"

#include "include/device/clint.hpp"
#include "include/device/plic.hpp"
#include "include/device/uart.hpp"
#include "include/device/framebuffer.hpp"
#include "include/device/virtio-keyboard.hpp"
#include "include/device/virtio-block.hpp"

constexpr uint32_t CLINT_BASE = 0x02000000;
constexpr uint32_t PLIC_BASE  = 0x0C000000;
constexpr uint32_t UART_BASE  = 0x10000000;
constexpr uint32_t FB_BASE    = 0x11000000;  
constexpr uint32_t VIRTIO_KEYBOARD_BASE = 0x12000000; // Native VirtIO MMIO Transport Space
constexpr uint32_t VIRTIO_BLOCK_BASE = 0x13000000;
constexpr uint32_t RAM_BASE   = 0x80000000;

constexpr uint32_t CLINT_SIZE = 0x10000;
constexpr uint32_t PLIC_SIZE  = 0x4000000;
constexpr uint32_t UART_SIZE  = 0x100;
constexpr uint32_t FB_SIZE    = 0x0012c000;  
constexpr uint32_t VIRTIO_KEYBOARD_SIZE = 0x1000;      // Standard 4KB MMIO configuration page
constexpr uint32_t VIRTIO_BLOCK_SIZE = 0x1000;
constexpr uint32_t RAM_SIZE   = 0x10000000; 

class Bus {
    public:
        CLINT *clint;
        PLIC *plic;
        UART *uart;
        RAM *ram;
        Framebuffer *framebuffer;
        VirtIO_Keyboard *virtio_keyboard;
        VirtIO_Block *virtio_block;

        Bus(CLINT *clint, PLIC *plic, UART *uart, RAM *ram, Framebuffer *framebuffer, VirtIO_Keyboard *keyboard, VirtIO_Block *virtio_block) 
            : clint(clint), plic(plic), uart(uart), ram(ram), framebuffer(framebuffer), virtio_keyboard(keyboard), virtio_block(virtio_block) {
        }

    template<typename T>
    inline T read(uint32_t address) {
        if (__builtin_expect(address >= RAM_BASE && address < RAM_BASE + RAM_SIZE, 1)) {
            return ram->read<T>(address - RAM_BASE);
        } 
        if (address >= FB_BASE && address < FB_BASE + FB_SIZE) {
            uint32_t offset = address - FB_BASE;
            uint32_t full_word = framebuffer->read_vram(offset & ~3);
            uint32_t shift = (offset & 3) * 8;
            return static_cast<T>(full_word >> shift);
        }
        if (address >= CLINT_BASE && address < CLINT_BASE + CLINT_SIZE) {
            return static_cast<T>(clint->read_reg(address - CLINT_BASE));
        } 
        if (address >= PLIC_BASE && address < PLIC_BASE + PLIC_SIZE) {
            return static_cast<T>(plic->read_reg(address - PLIC_BASE));
        } 
        if (address >= VIRTIO_KEYBOARD_BASE && address < VIRTIO_KEYBOARD_BASE + VIRTIO_KEYBOARD_SIZE) {
            return static_cast<T>(virtio_keyboard->read_reg(address - VIRTIO_KEYBOARD_BASE));
        }
        if (address >= VIRTIO_BLOCK_BASE && address < VIRTIO_BLOCK_BASE + VIRTIO_BLOCK_SIZE) {
            return static_cast<T>(virtio_block->read_reg(address - VIRTIO_BLOCK_BASE));
        }
        if (address >= UART_BASE && address < UART_BASE + UART_SIZE) {
            uint32_t offset = address - UART_BASE;
            if (offset < 8) {
                return static_cast<T>(uart->read_reg(offset));
            }
            return static_cast<T>(0);
        }
        return static_cast<T>(0xFFFFFFFF);
    }

    template<typename T>
    inline void write(uint32_t address, uint32_t value) {
        T masked_value = static_cast<T>(value);
        if (address >= RAM_BASE && address < RAM_BASE + RAM_SIZE) {
            ram->write<T>(address - RAM_BASE, masked_value);
            return;
        } 
        if (address >= FB_BASE && address < FB_BASE + FB_SIZE) {
            framebuffer->write_vram(address - FB_BASE, value, sizeof(T));
            return;
        }
        if (address >= CLINT_BASE && address < CLINT_BASE + CLINT_SIZE) {
            clint->write_reg(address - CLINT_BASE, masked_value);
            return;
        } 
        if (address >= PLIC_BASE && address < PLIC_BASE + PLIC_SIZE) {
            plic->write_reg(address - PLIC_BASE, masked_value);
            return;
        }
        if (address >= VIRTIO_KEYBOARD_BASE && address < VIRTIO_KEYBOARD_BASE + VIRTIO_KEYBOARD_SIZE) {
            virtio_keyboard->write_reg(address - VIRTIO_KEYBOARD_BASE, value);
        }
        if (address >= VIRTIO_BLOCK_BASE && address < VIRTIO_BLOCK_BASE + VIRTIO_BLOCK_SIZE) {
            virtio_block->write_reg(address - VIRTIO_BLOCK_BASE, value);
        }
        if (address >= UART_BASE && address < UART_BASE + UART_SIZE) {
            uint32_t offset = address - UART_BASE;
            if (offset < 8) {
                uart->write_reg(offset, static_cast<uint8_t>(masked_value));
            }
            return;
        }
    }
};
#endif
