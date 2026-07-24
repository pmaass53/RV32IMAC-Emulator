#ifndef CLINT_HPP
#define CLINT_HPP

#include <cstdint>
class CLINT {
    public:
        uint32_t MSIP = 0;
        uint32_t MTIP = 0;
        uint64_t MTIMECMP = 0xFFFFFFFFFFFFFFFFULL;
        uint64_t MTIME = 0;

        uint32_t read_reg(uint32_t offset);
        void write_reg(uint32_t offset, uint32_t val);
        inline void update() {
            if (MTIME >= MTIMECMP) {
                MTIP = 1;
            } else {
                MTIP = 0;
            }
        }
        inline void tick() {
            MTIME++;
            update();
        }
};

#endif