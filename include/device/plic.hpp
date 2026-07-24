#ifndef PLIC_HPP
#define PLIC_HPP

#include <cstdint>

class PLIC {
    public:
        static constexpr uint32_t ID_UART = 0x0000000A;
        static constexpr uint32_t ID_VIRTIO_KEYBOARD = 0x0000000C;
        static constexpr uint32_t ID_VIRTIO_BLOCK = 0x0000000E;

        uint32_t MEIP = 0;
        uint32_t SEIP = 0;
        
        // "global" registers
        uint32_t priority[1024] = {0};
        uint32_t pending[32] = {0};
        uint32_t active[32] = {0};
        uint32_t levels[32] = {0};
        
        // m_enable and s_enable support 1024 targets divided into 32-bit registers (32 words each)
        uint32_t m_enable[32] = {0};
        uint32_t m_threshold = 0;
        
        uint32_t s_enable[32] = {0};
        uint32_t s_threshold = 0;

        uint32_t read_reg(uint32_t offset);
        void write_reg(uint32_t offset, uint32_t val);

        void set_pending(uint32_t id);
        void clear_pending(uint32_t id);

        inline void update() {
            MEIP = 0;
            SEIP = 0;

            for (uint32_t i = 0; i < 32; i++) {
                uint32_t m_ready = (pending[i] | levels[i]) & ~active[i] & m_enable[i];
                uint32_t s_ready = (pending[i] | levels[i]) & ~active[i] & s_enable[i];
                
                if (m_ready != 0) {
                    for (uint32_t bit = 0; bit < 32; bit++) {
                        uint32_t id = (i * 32) + bit;
                        if (id == 0) continue;
                        
                        if ((m_ready & (1 << bit)) && priority[id] > m_threshold) {
                            MEIP = 1;
                        }
                    }
                }
                if (s_ready != 0) {
                    for (uint32_t bit = 0; bit < 32; bit++) {
                        uint32_t id = (i * 32) + bit;
                        if (id == 0) continue;
                        
                        if ((s_ready & (1 << bit)) && priority[id] > s_threshold) {
                            SEIP = 1;
                        }
                    }
                }
            }
        }
    };
#endif