#include "include/device/plic.hpp"

#include <cstdint>

uint32_t PLIC::read_reg(uint32_t offset) {
    // Priority Registers (0x000000 - 0x000FFF)
    if (offset <= 0x000FFF) {
        return priority[offset >> 2];
    } 
    // Pending Registers (0x001000 - 0x00107F)
    else if (offset >= 0x001000 && offset <= 0x00107F) {
        uint32_t idx = (offset - 0x1000) >> 2;
        return pending[idx] | levels[idx];
    } 
    // Enable Registers (0x002000 - 0x003FFF)
    else if (offset >= 0x002000 && offset <= 0x003FFF) {
        uint32_t contextid = (offset - 0x002000) / 0x80;
        uint32_t word_idx  = ((offset - 0x002000) % 0x80) >> 2;
        
        if (contextid == 0) return m_enable[word_idx];
        if (contextid == 1) return s_enable[word_idx];
    } 
    // Threshold and Claim/Complete Registers (0x200000+)
    else if (offset >= 0x200000) {
        uint32_t contextid = (offset - 0x200000) / 0x1000;
        uint32_t reg_off   = (offset - 0x200000) % 0x1000;

        if (contextid == 0) { // Machine Mode
            if (reg_off == 0) {
                return m_threshold;
            } else if (reg_off == 4) {
                // CLAIM READ
                uint32_t claim_id = 0;
                uint32_t max_priority = 0;
                for (uint32_t i = 0; i < 32; i++) {
                    uint32_t ready = (pending[i] | levels[i]) & ~active[i] & m_enable[i];
                    if (ready == 0) continue;
                    
                    for (uint32_t bit = 0; bit < 32; bit++) {
                        uint32_t id = (i * 32) + bit;
                        if (id == 0) continue;
                        
                        if (ready & (1 << bit)) {
                            if (priority[id] > m_threshold && priority[id] > max_priority) {
                                max_priority = priority[id];
                                claim_id = id;
                            }
                        }
                    }
                }
                if (claim_id > 0) {
                    pending[claim_id / 32] &= ~(1 << (claim_id % 32));
                    active[claim_id / 32] |= (1 << (claim_id % 32));
                }
                update();
                return claim_id;
            }
        } 
        else if (contextid == 1) { // Supervisor Mode
            if (reg_off == 0) {
                return s_threshold;
            } else if (reg_off == 4) {
                // CLAIM READ
                uint32_t claim_id = 0;
                uint32_t max_priority = 0;
                for (uint32_t i = 0; i < 32; i++) {
                    uint32_t ready = (pending[i] | levels[i]) & ~active[i] & s_enable[i];
                    if (ready == 0) continue;
                    
                    for (uint32_t bit = 0; bit < 32; bit++) {
                        uint32_t id = (i * 32) + bit;
                        if (id == 0) continue;
                        
                        if (ready & (1 << bit)) {
                            if (priority[id] > s_threshold && priority[id] > max_priority) {
                                max_priority = priority[id];
                                claim_id = id;
                            }
                        }
                    }
                }
                if (claim_id > 0) {
                    pending[claim_id / 32] &= ~(1 << (claim_id % 32));
                    active[claim_id / 32] |= (1 << (claim_id % 32));
                }
                update();
                return claim_id;
            }
        }
    }
    return 0; 
}
void PLIC::write_reg(uint32_t offset, uint32_t val) {
    if (offset <= 0x000FFF) {
        uint32_t id = offset >> 2;
        if (id == 0) return;
        priority[id] = val;
    } 
    else if (offset >= 0x002000 && offset <= 0x003FFF) {
        uint32_t contextid = (offset - 0x002000) / 0x80;
        uint32_t word_idx  = ((offset - 0x002000) % 0x80) >> 2;
        
        if (contextid == 0) m_enable[word_idx] = val;
        if (contextid == 1) {
            s_enable[word_idx] = val;
        }
    } 
    else if (offset >= 0x200000) {
        uint32_t contextid = (offset - 0x200000) / 0x1000;
        uint32_t reg_off   = (offset - 0x200000) % 0x1000;

        if (contextid == 0) {
            if (reg_off == 0) {
                m_threshold = val;
            } else if (reg_off == 4) {
                if (val > 0 && val < 1024) {
                    active[val / 32] &= ~(1 << (val % 32));
                }
            }
        } 
        else if (contextid == 1) {
            if (reg_off == 0) {
                s_threshold = val;
            } else if (reg_off == 4) {
                if (val > 0 && val < 1024) {
                    active[val / 32] &= ~(1 << (val % 32));
                }
            }
        }
    }
    update();
}

void PLIC::set_pending(uint32_t id) {
    if (id == 0 || id >= 1024) return;
    pending[id / 32] |= (1 << (id % 32));
    levels[id / 32] |= (1 << (id % 32));
    update();
}
void PLIC::clear_pending(uint32_t id) {
    if (id == 0 || id >= 1024) return;
    levels[id / 32] &= ~(1 << (id % 32));
    // NOTE: pending is intentionally left alone here. It's a latch
    // that should only be cleared when a hart actually claims the
    // interrupt (see the claim-read logic above), not whenever the
    // device's raw line happens to drop. Clearing it here lets an
    // asserted-then-withdrawn request disappear before any hart
    // gets a chance to claim it.
    update();
}