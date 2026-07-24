#ifndef VIRTIO_HPP
#define VIRTIO_HPP

#include <cstdint>
#include <vector>

#include "include/core/ram.hpp"

#include "include/device/plic.hpp"

#define VIRTIO_MAGIC_VALUE 0x74726976
#define VIRTIO_VENDOR_QEMU 0x554D4551
#define VIRTIO_VERSION_NUMBER 0x2

class VirtIO {
public:
    static constexpr uint32_t queue_size = 128;

    struct VirtqueueState {
        uint32_t num_max = 256;
        uint32_t num = 0;
        uint32_t ready = 0;

        uint64_t descriptor_address = 0;
        uint64_t avail_addr = 0;
        uint64_t used_addr = 0;
        
        uint16_t last_avail_idx = 0; 
        uint16_t last_used_idx = 0;

        void reset() {
            num = 0;
            ready = 0;
            descriptor_address = 0;
            avail_addr = 0;
            used_addr = 0;
            last_avail_idx = 0;
            last_used_idx = 0;
        }
    };
    struct VirtDesc {
        uint64_t addr;
        uint32_t len;
        uint16_t flags;
        uint16_t next;
    };

protected:
    PLIC *plic;
    RAM *ram;
    uint32_t device_id;
    uint64_t device_features;
    uint32_t device_feature_sel = 0;

    uint64_t driver_features = 0;
    uint32_t driver_feature_sel = 0;

    uint32_t queue_sel = 0;
    std::vector<VirtqueueState> queues;

    uint32_t interrupt_status = 0;
    uint32_t status = 0;
    uint32_t config_generation = 0; 

public:
    VirtIO(uint32_t dev_id, uint64_t features, uint32_t num_queues, PLIC *plic, RAM *ram)
        : plic(plic), ram(ram), device_id(dev_id), device_features(features) {
        queues.resize(num_queues);
    }
    virtual ~VirtIO() = default;

    uint32_t read_reg(uint32_t offset) {
        if (offset >= 0x100) {
            return read_config(offset - 0x100);
        }
        switch (offset) {
            case 0x00: return VIRTIO_MAGIC_VALUE;
            case 0x04: return VIRTIO_VERSION_NUMBER;
            case 0x08: return device_id;
            case 0x0C: return VIRTIO_VENDOR_QEMU;
            case 0x10: 
                if (device_feature_sel == 0) return static_cast<uint32_t>(device_features & 0xFFFFFFFF);
                if (device_feature_sel == 1) return static_cast<uint32_t>(device_features >> 32);
                return 0;
            case 0x34: return (queue_sel < queues.size()) ? queues[queue_sel].num_max : 0;
            case 0x44: return (queue_sel < queues.size()) ? queues[queue_sel].ready : 0;
            case 0x60: return interrupt_status;
            case 0x70: return status;
            case 0xFC: return config_generation;
            default:   return 0;
        }
    }

    void write_reg(uint32_t offset, uint32_t val) {
        if (offset >= 0x100) {
            write_config(offset - 0x100, val);
            return;
        }
        switch (offset) {
            case 0x14: device_feature_sel = val; break;
            case 0x20: 
                if (driver_feature_sel == 0) {
                    driver_features = (driver_features & 0xFFFFFFFF00000000ULL) | val;
                } else if (driver_feature_sel == 1) {
                    driver_features = (driver_features & 0x00000000FFFFFFFFULL) | (static_cast<uint64_t>(val) << 32);
                }
                break;
            case 0x24: driver_feature_sel = val; break;
            case 0x30: queue_sel = val; break;
            case 0x38: 
                if (queue_sel < queues.size()) {
                    queues[queue_sel].num = val;
                    if (val == 0) queues[queue_sel].ready = 0; 
                }
                break;
            case 0x44: 
                if (queue_sel < queues.size()) {
                    queues[queue_sel].ready = val & 1;
                }
                break;
            case 0x50: process_queue_request(val); break;
            case 0x64: 
                interrupt_status &= ~val;
                if (interrupt_status == 0) {
                    clear_hardware_interrupt_line();
                }
                break;
            case 0x70: 
                status = val;
                if (status == 0) { 
                    reset_device();
                }
                break;
            case 0x80: 
                if (queue_sel < queues.size()) queues[queue_sel].descriptor_address = (queues[queue_sel].descriptor_address & 0xFFFFFFFF00000000ULL) | val;
                break;
            case 0x84: 
                if (queue_sel < queues.size()) queues[queue_sel].descriptor_address = (queues[queue_sel].descriptor_address & 0x00000000FFFFFFFFULL) | (static_cast<uint64_t>(val) << 32);
                break;
            case 0x90: 
                if (queue_sel < queues.size()) queues[queue_sel].avail_addr = (queues[queue_sel].avail_addr & 0xFFFFFFFF00000000ULL) | val;
                break;
            case 0x94: 
                if (queue_sel < queues.size()) queues[queue_sel].avail_addr = (queues[queue_sel].avail_addr & 0x00000000FFFFFFFFULL) | (static_cast<uint64_t>(val) << 32);
                break;
            case 0xA0: 
                if (queue_sel < queues.size()) queues[queue_sel].used_addr = (queues[queue_sel].used_addr & 0xFFFFFFFF00000000ULL) | val;
                break;
            case 0xA4: 
                if (queue_sel < queues.size()) queues[queue_sel].used_addr = (queues[queue_sel].used_addr & 0x00000000FFFFFFFFULL) | (static_cast<uint64_t>(val) << 32);
                break;
        }
    }

    void reset_device() {
        driver_features = 0;
        device_feature_sel = 0;
        driver_feature_sel = 0;
        queue_sel = 0;
        interrupt_status = 0;
        for (auto &q : queues) {
            q.reset();
        }
    }

    void process_queue_request(uint32_t q_index) {
        if (q_index >= queues.size() || !queues[q_index].ready)
            return;
        execute(q_index);
    }

    virtual void clear_hardware_interrupt_line() {}
    virtual void execute(uint32_t q_index) = 0;
    virtual uint32_t read_config(uint32_t offset) { return 0; }
    virtual void write_config(uint32_t offset, uint32_t val) {}
};

#endif