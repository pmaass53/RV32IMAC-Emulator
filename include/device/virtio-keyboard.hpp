#pragma once

#ifndef VIRTIO_KEYBOARD
#define VIRTIO_KEYBOARD

#include <cstdint>
#include <cstring>

#include "include/core/ram.hpp"

#include "include/device/virtio.hpp"
#include "include/device/plic.hpp"

class VirtIO_Keyboard : public VirtIO {
private:
    static constexpr uint32_t dev_id = 0x12; // VIRTIO_ID_INPUT
    static constexpr uint64_t features = 0x100000000ULL; // VIRTIO_F_VERSION_1 (Bit 32)
    
    static constexpr uint16_t EVENT_SYNC = 0x0;
    static constexpr uint16_t EVENT_KEY = 0x1;
    
    // Memory mapping constraint boundary
    static constexpr uint32_t RAM_BASE = 0x80000000;

    // VirtIO Input Config Selectors
    static constexpr uint8_t VIRTIO_INPUT_CFG_ID_NAME   = 0x01;
    static constexpr uint8_t VIRTIO_INPUT_CFG_EV_BITS   = 0x11;

    uint8_t cfg_select = 0;
    uint8_t cfg_subsel = 0;

    struct virtio_input_event {
        uint16_t type;
        uint16_t code;
        uint32_t value;
    };

public:
    VirtIO_Keyboard(PLIC *plic, RAM *ram) 
        : VirtIO(dev_id, features, 2, plic, ram) {
        reset_keyboard_state();
    }

    void clear_hardware_interrupt_line() override {
        plic->clear_pending(PLIC::ID_VIRTIO_KEYBOARD);
    }

    void reset_keyboard_state() {
        reset_device();
        cfg_select = 0;
        cfg_subsel = 0;
    }

    uint32_t read_config(uint32_t offset) override {
        uint32_t word = 0;
        for (int i = 0; i < 4; ++i) {
            uint8_t byte_val = read_config_byte(offset + i);
            word |= (static_cast<uint32_t>(byte_val) << (i * 8));
        }
        return word;
    }

    void write_config(uint32_t offset, uint32_t val) override {
        for (int i = 0; i < 4; ++i) {
            uint8_t byte_val = (val >> (i * 8)) & 0xFF;
            write_config_byte(offset + i, byte_val);
        }
    }

    void execute(uint32_t q_index) override {
        if (q_index == 0) {
            // Queue 0 is the event queue where Linux leaves empty buffers for us to fill
            // std::cout << "VirtIO Keyboard: Linux added event buffers to Queue 0\n";
        }
    }

    bool emit_single_event(uint16_t type, uint16_t code, uint32_t value) {
        if (!queues[0].ready || queues[0].num == 0) return false;
        uint32_t q_size = queues[0].num;

        // Native 32-bit layout assignments
        uint32_t avail_addr = static_cast<uint32_t>(queues[0].avail_addr);
        uint32_t desc_addr  = static_cast<uint32_t>(queues[0].descriptor_address);
        uint32_t used_addr  = static_cast<uint32_t>(queues[0].used_addr);

        // Fetch indices from the guest ring using the queue-specific tracker
        uint16_t driver_avail_idx = ram->read<uint16_t>(avail_addr + 2 - RAM_BASE);
        if (driver_avail_idx == queues[0].last_avail_idx) return false;

        uint32_t avail_slot = avail_addr + 4 + (queues[0].last_avail_idx % q_size) * 2;
        uint16_t desc_id = ram->read<uint16_t>(avail_slot - RAM_BASE);

        uint32_t desc_table_addr = desc_addr + (desc_id * 16);
        uint32_t buffer_ptr = ram->read<uint32_t>(desc_table_addr + 0 - RAM_BASE);
        uint32_t buffer_len = ram->read<uint32_t>(desc_table_addr + 8 - RAM_BASE);

        if (buffer_len < sizeof(virtio_input_event)) {
            queues[0].last_avail_idx++;
            return false;
        }

        uint32_t word0 = (static_cast<uint32_t>(code) << 16) | type;
        uint32_t word1 = value;
        
        // Write the input payload packet to RAM with proper offsets applied
        ram->write<uint32_t>(buffer_ptr + 0 - RAM_BASE, word0);
        ram->write<uint32_t>(buffer_ptr + 4 - RAM_BASE, word1);

        uint16_t driver_used_idx = ram->read<uint16_t>(used_addr + 2 - RAM_BASE);
        uint32_t used_slot_addr = used_addr + 4 + (driver_used_idx % q_size) * 8;
        
        ram->write<uint32_t>(used_slot_addr + 0 - RAM_BASE, desc_id);
        ram->write<uint32_t>(used_slot_addr + 4 - RAM_BASE, sizeof(virtio_input_event));
        ram->write<uint16_t>(used_addr + 2 - RAM_BASE, driver_used_idx + 1);

        queues[0].last_avail_idx++;
        return true;
    }

    void push_key_event(uint16_t code, uint32_t value) {
        if (!emit_single_event(EVENT_KEY, code, value)) return;
        emit_single_event(EVENT_SYNC, 0, 0); // Terminate transaction chain with an alignment sync
        
        interrupt_status |= 0x1; 
        plic->set_pending(PLIC::ID_VIRTIO_KEYBOARD);
    }

private:
    uint8_t read_config_byte(uint32_t offset) {
        if (offset == 0) return cfg_select;
        if (offset == 1) return cfg_subsel;
        if (offset == 2) { 
            if (cfg_select == VIRTIO_INPUT_CFG_ID_NAME) return 13; 
            if (cfg_select == VIRTIO_INPUT_CFG_EV_BITS && cfg_subsel == EVENT_KEY) return 128;
            return 0;
        }
        if (offset >= 3 && offset < 8) return 0;
        uint32_t data_idx = offset - 8;
        if (cfg_select == VIRTIO_INPUT_CFG_ID_NAME) {
            const char* name = "RV32 Keyboard";
            if (data_idx < strlen(name)) return name[data_idx];
        }
        if (cfg_select == VIRTIO_INPUT_CFG_EV_BITS) {
            if (cfg_subsel == 0) {
                if (data_idx == 0) return 0x03; 
            }
            if (cfg_subsel == EVENT_KEY && data_idx < 128) {
                return 0xFF; 
            }
        }
        return 0;
    }

    void write_config_byte(uint32_t offset, uint8_t val) {
        if (offset == 0) cfg_select = val;
        if (offset == 1) cfg_subsel = val;
    }
};

#endif