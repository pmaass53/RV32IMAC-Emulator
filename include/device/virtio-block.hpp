#pragma once
#ifndef VIRTIO_BLOCK
#define VIRTIO_BLOCK

#include <cstdint>
#include <cstring>
#include <fstream>
#include <iostream>
#include <vector>
#include <algorithm>

#include "include/core/ram.hpp"

#include "include/device/virtio.hpp"
#include "include/device/plic.hpp"

class VirtIO_Block : public VirtIO {
private:
    static constexpr uint32_t dev_id = 0x02; // VIRTIO_ID_BLOCK
    static constexpr uint64_t features = 0x100000000ULL; // VIRTIO_F_VERSION_1 (Bit 32)

    // Memory mapping constraint boundary
    static constexpr uint64_t RAM_BASE = 0x80000000ULL;

    // Request Types
    static constexpr uint32_t VIRTIO_BLK_T_IN    = 0; // Read from disk
    static constexpr uint32_t VIRTIO_BLK_T_OUT   = 1; // Write to disk
    static constexpr uint32_t VIRTIO_BLK_T_FLUSH = 4; // Flush cache

    // Status Responses
    static constexpr uint8_t VIRTIO_BLK_S_OK     = 0;
    static constexpr uint8_t VIRTIO_BLK_S_IOERR  = 1;
    static constexpr uint8_t VIRTIO_BLK_S_UNSUPP = 2;

    // Descriptor Flags
    static constexpr uint16_t VRING_DESC_F_NEXT = 0x1;

    // Host Disk File Handle & Geometry
    std::fstream disk_file;
    uint64_t capacity_sectors = 0;

#pragma pack(push, 1)
    struct virtio_blk_outheader {
        uint32_t type;
        uint32_t ioprio;
        uint64_t sector;
    };
#pragma pack(pop)

public:
    VirtIO_Block(PLIC *plic, RAM *ram, const char* img_path) 
        : VirtIO(dev_id, features, 1, plic, ram) {
        
        if (img_path) {
            disk_file.open(img_path, std::ios::in | std::ios::out | std::ios::binary);
            if (!disk_file.is_open()) {
                std::cerr << "VirtIO-Block Error: Failed to open image file: " << img_path << std::endl;
            } else {
                disk_file.seekg(0, std::ios::end);
                uint64_t file_size = disk_file.tellg();
                capacity_sectors = file_size / 512;
                std::cout << "VirtIO-Block: Attached " << img_path 
                          << " (" << capacity_sectors << " sectors, "
                          << (file_size / (1024 * 1024)) << " MB)\n";
            }
        }
        reset_block_state();
    }

    ~VirtIO_Block() {
        if (disk_file.is_open()) {
            disk_file.close();
        }
    }

    void clear_hardware_interrupt_line() override {
        plic->clear_pending(PLIC::ID_VIRTIO_BLOCK);
    }

    void reset_block_state() {
        reset_device();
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
        // Block configuration space is read-only capacity for this basic device
    }

        void execute(uint32_t q_index) override {
        // Ensure accurate tracking referencing your base VirtIO queues layout
        if (q_index != 0 || !queues[0].ready || queues[0].num == 0) return;

        uint32_t q_size     = queues[0].num;
        uint64_t avail_addr = queues[0].avail_addr;
        uint64_t desc_addr  = queues[0].descriptor_address;
        uint64_t used_addr  = queues[0].used_addr;

        // Check the volatile available index written into guest RAM by Linux
        uint16_t driver_avail_idx = ram->read<uint16_t>(avail_addr + 2 - RAM_BASE);
        bool processed_any = false;

        while (queues[0].last_avail_idx != driver_avail_idx) {
            // Get head descriptor index from available ring via safe wrapping mechanics
            uint64_t avail_slot = avail_addr + 4 + (queues[0].last_avail_idx % q_size) * 2;
            uint16_t head_desc_id = ram->read<uint16_t>(avail_slot - RAM_BASE);

            // Execute actual disk reads, writes, or flushes
            uint32_t total_written = process_descriptor_chain(desc_addr, head_desc_id);

            // Write into the next vacant slot inside the used ring using our monotonic tracker
            uint64_t used_slot_addr = used_addr + 4 + (queues[0].last_used_idx % q_size) * 8;
            
            ram->write<uint32_t>(used_slot_addr + 0 - RAM_BASE, head_desc_id);
            ram->write<uint32_t>(used_slot_addr + 4 - RAM_BASE, total_written);

            // Keep indices strictly incrementing across both rings
            queues[0].last_avail_idx++;
            queues[0].last_used_idx++;
            processed_any = true;
        }

        if (processed_any) {
            // Flush out the absolute used counter directly back to guest storage
            ram->write<uint16_t>(used_addr + 2 - RAM_BASE, queues[0].last_used_idx);

            // Signal PLIC that disk tasks are finished
            interrupt_status |= 0x1;
            plic->set_pending(PLIC::ID_VIRTIO_BLOCK);
        }
    }

private:
    VirtDesc read_descriptor(uint64_t desc_table_addr, uint16_t desc_id) {
        uint64_t entry_addr = desc_table_addr + (desc_id * 16);
        VirtDesc desc;
        // Support full 64-bit physical addresses from guest drivers
        uint32_t low  = ram->read<uint32_t>(entry_addr + 0 - RAM_BASE);
        uint32_t high = ram->read<uint32_t>(entry_addr + 4 - RAM_BASE);
        desc.addr  = (static_cast<uint64_t>(high) << 32) | low;
        desc.len   = ram->read<uint32_t>(entry_addr + 8 - RAM_BASE);
        desc.flags = ram->read<uint16_t>(entry_addr + 12 - RAM_BASE);
        desc.next  = ram->read<uint16_t>(entry_addr + 14 - RAM_BASE);
        return desc;
    }

    uint32_t process_descriptor_chain(uint64_t desc_table_addr, uint16_t head_id) {
        // 1. Read Header Descriptor
        VirtDesc desc_header = read_descriptor(desc_table_addr, head_id);
        if (!(desc_header.flags & VRING_DESC_F_NEXT) || desc_header.len < sizeof(virtio_blk_outheader)) {
            return 0;
        }

        virtio_blk_outheader header;
        uint64_t header_ptr = desc_header.addr;
        
        // Read header byte-by-byte safely via 32-bit memory calls
        for (size_t i = 0; i < sizeof(header); i += 4) {
            uint32_t val = ram->read<uint32_t>(header_ptr + i - RAM_BASE);
            size_t copy_bytes = std::min(static_cast<size_t>(4), sizeof(header) - i);
            std::memcpy(reinterpret_cast<uint8_t*>(&header) + i, &val, copy_bytes);
        }

        // 2. Read Data Descriptor
        VirtDesc desc_data = read_descriptor(desc_table_addr, desc_header.next);
        if (!(desc_data.flags & VRING_DESC_F_NEXT)) {
            return 0;
        }

        // 3. Read Status Descriptor
        VirtDesc desc_status = read_descriptor(desc_table_addr, desc_data.next);

        uint64_t data_ram_ptr   = desc_data.addr;
        uint64_t status_ram_ptr = desc_status.addr;

        uint64_t file_offset = header.sector * 512;
        uint8_t status = VIRTIO_BLK_S_OK;
        uint32_t bytes_written = 0;

        if (!disk_file.is_open()) {
            status = VIRTIO_BLK_S_IOERR;
        } else if (header.type == VIRTIO_BLK_T_IN) { // DISK READ
            disk_file.seekg(file_offset);
            
            std::vector<char> buffer(desc_data.len, 0);
            disk_file.read(buffer.data(), desc_data.len);

            // Dynamic byte-accurate RAM writer instead of hard alignment logic
            uint32_t i = 0;
            while (i < desc_data.len) {
                uint32_t remaining = desc_data.len - i;
                if (remaining >= 4) {
                    uint32_t word;
                    std::memcpy(&word, buffer.data() + i, 4);
                    ram->write<uint32_t>(data_ram_ptr + i - RAM_BASE, word);
                    i += 4;
                } else {
                    // Leftover tail bytes processed single-byte style
                    ram->write<uint8_t>(data_ram_ptr + i - RAM_BASE, static_cast<uint8_t>(buffer[i]));
                    i += 1;
                }
            }
            bytes_written = desc_data.len;
        } else if (header.type == VIRTIO_BLK_T_OUT) { // DISK WRITE
            disk_file.seekp(file_offset);
            std::vector<char> buffer(desc_data.len, 0);

            // Byte-accurate RAM reader
            uint32_t i = 0;
            while (i < desc_data.len) {
                uint32_t remaining = desc_data.len - i;
                if (remaining >= 4) {
                    uint32_t word = ram->read<uint32_t>(data_ram_ptr + i - RAM_BASE);
                    std::memcpy(buffer.data() + i, &word, 4);
                    i += 4;
                } else {
                    uint8_t b = ram->read<uint8_t>(data_ram_ptr + i - RAM_BASE);
                    buffer[i] = static_cast<char>(b);
                    i += 1;
                }
            }
            disk_file.write(buffer.data(), desc_data.len);
            disk_file.flush();
        } else if (header.type == VIRTIO_BLK_T_FLUSH) { // DISK FLUSH
            disk_file.flush();
        } else {
            status = VIRTIO_BLK_S_UNSUPP;
        }

        // Write status byte back to guest RAM
        ram->write<uint8_t>(status_ram_ptr - RAM_BASE, status);

        // Status block consumes 1 byte of the payload sequence reported to the descriptor
        return bytes_written + 1; 
    }

    uint8_t read_config_byte(uint32_t offset) {
        if (offset < 8) {
            return (capacity_sectors >> (offset * 8)) & 0xFF;
        }
        return 0;
    }
};

#endif
