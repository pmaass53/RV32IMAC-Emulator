#include "include/core/cpu.hpp"

#include <algorithm>

#include "include/core/bus.hpp"

CPU::CPU(Bus* busptr, uint32_t ram_start) : next_pc(ram_start), bus(busptr) {
}
uint32_t CPU::decompress(uint32_t ci) {
    uint16_t c = static_cast<uint16_t>(ci & 0xFFFF);
 
    uint32_t op  = c & 0x3;       // bits [1:0]
    uint32_t f3  = (c >> 13) & 0x7; // bits [15:13]
 
    // Helper lambdas for register mapping
    auto rp1 = [&]() -> uint32_t { return ((c >> 7) & 0x7) + 8; };
    auto rp2 = [&]() -> uint32_t { return ((c >> 2) & 0x7) + 8; };

    // Unified helper for CJ-type (used by C.JAL and C.J)
    auto get_cj_offset = [&]() -> int32_t {
        uint32_t bit_11   = (c >> 12) & 0x1; // inst[12] -> imm[11]
        uint32_t bit_10   = (c >> 8)  & 0x1; // inst[8]  -> imm[10]
        uint32_t bit_9_8  = (c >> 9)  & 0x3; // inst[10:9] -> imm[9:8]
        uint32_t bit_7    = (c >> 6)  & 0x1; // inst[6]  -> imm[7]
        uint32_t bit_6    = (c >> 7)  & 0x1; // inst[7]  -> imm[6]
        uint32_t bit_5    = (c >> 2)  & 0x1; // inst[2]  -> imm[5]
        uint32_t bit_4    = (c >> 11) & 0x1; // inst[11] -> imm[4]
        uint32_t bit_3_1  = (c >> 3)  & 0x7; // inst[5:3] -> imm[3:1]

        int32_t offset = (bit_11  << 11) |
                         (bit_10  << 10) |
                         (bit_9_8 << 8)  |
                         (bit_7   << 7)  |
                         (bit_6   << 6)  |
                         (bit_5   << 5)  |
                         (bit_4   << 4)  |
                         (bit_3_1 << 1);

        if (bit_11) {
            offset |= 0xFFFFF000; // Sign-extend 12-bit immediate
        }
        return offset;
    };
 
    switch (op) {
    case 0x0: // Quadrant 0
        switch (f3) {
        case 0x0: { // C.ADDI4SPN -> addi rd', x2, nzuimm
            uint32_t rd = rp2();
            uint32_t imm = ((c >> 6) & 1) << 2  |
                           ((c >> 5) & 1) << 3  |
                           ((c >> 11) & 0x3) << 4 |
                           ((c >> 7) & 0xF) << 6;
            if (imm == 0) return 0; // reserved
            return (imm << 20) | (2 << 15) | (0 << 12) | (rd << 7) | 0x13;
        }
        case 0x2: { // C.LW -> lw rd', offset(rs1')
            uint32_t rd  = rp2();
            uint32_t rs1 = rp1();
            uint32_t imm = ((c >> 6) & 1) << 2   |  // offset[2] = c[6]
                           ((c >> 10) & 0x7) << 3 |  // offset[5:3] = c[12:10] (3 bits)
                           ((c >> 5) & 1) << 6;      // offset[6] = c[5]
            return (imm << 20) | (rs1 << 15) | (2 << 12) | (rd << 7) | 0x03;
        }
        case 0x6: { // C.SW -> sw rs2', offset(rs1')
            uint32_t rs1 = rp1();
            uint32_t rs2 = rp2();
            uint32_t imm = ((c >> 6) & 1) << 2   |  // offset[2] = c[6]
                           ((c >> 10) & 0x7) << 3 |  // offset[5:3] = c[12:10] (3 bits)
                           ((c >> 5) & 1) << 6;      // offset[6] = c[5]
            uint32_t imm_hi = (imm >> 5) & 0x7F;
            uint32_t imm_lo = imm & 0x1F;
            return (imm_hi << 25) | (rs2 << 20) | (rs1 << 15) | (2 << 12) | (imm_lo << 7) | 0x23;
        }
        default: return 0;
        }
 
    case 0x1: // Quadrant 1
        switch (f3) {
        case 0x0: { // C.NOP / C.ADDI -> addi rd, rd, nzimm
            uint32_t rd  = (c >> 7) & 0x1F;
            int32_t imm  = ((c >> 2) & 0x1F) | (((c >> 12) & 1) ? 0xFFFFFFE0 : 0);
            return ((imm & 0xFFF) << 20) | (rd << 15) | (0 << 12) | (rd << 7) | 0x13;
        }
        case 0x1: { // C.JAL -> jal x1, offset
            int32_t offset = get_cj_offset();
            uint32_t u = static_cast<uint32_t>(offset);
            
            // Map continuous offset to standard J-Type format: [20] [10:1] [11] [19:12]
            uint32_t j_imm_20    = (u >> 20) & 0x1;
            uint32_t j_imm_10_1  = (u >> 1)  & 0x3FF;
            uint32_t j_imm_11    = (u >> 11) & 0x1;
            uint32_t j_imm_19_12 = (u >> 12) & 0xFF;

            return (j_imm_20 << 31)    |
                   (j_imm_10_1 << 21)  |
                   (j_imm_11 << 20)    |
                   (j_imm_19_12 << 12) |
                   (1 << 7)            | // rd = x1 (ra)
                   0x6F;                 // Opcode JAL
        }
        case 0x2: { // C.LI -> addi rd, x0, imm
            uint32_t rd  = (c >> 7) & 0x1F;
            int32_t imm  = ((c >> 2) & 0x1F) | (((c >> 12) & 1) ? 0xFFFFFFE0 : 0);
            return ((imm & 0xFFF) << 20) | (0 << 15) | (0 << 12) | (rd << 7) | 0x13;
        }
        case 0x3: {
            uint32_t rd = (c >> 7) & 0x1F;
            if (rd == 2) { // C.ADDI16SP -> addi x2, x2, nzimm*16
                int32_t imm = ((c >> 6) & 1) << 4  |
                              ((c >> 2) & 1) << 5  |
                              ((c >> 5) & 1) << 6  |
                              ((c >> 3) & 0x3) << 7 |
                              (((c >> 12) & 1) ? 0xFFFFFE00 : 0);
                if (imm == 0) return 0;
                return ((imm & 0xFFF) << 20) | (2 << 15) | (0 << 12) | (2 << 7) | 0x13;
            } else { // C.LUI -> lui rd, nzimm
                if (rd == 0) return 0; // Reserved
                int32_t imm = (((c >> 2) & 0x1F) | (((c >> 12) & 1) ? 0xFFFFFFE0 : 0)) << 12;
                if (imm == 0) return 0;
                return (imm & 0xFFFFF000) | (rd << 7) | 0x37;
            }
        }
        case 0x4: { // Narrow shifts / logical pool
            uint32_t rs1 = rp1();
            uint32_t f2  = (c >> 10) & 0x3;
            uint32_t shamt = (c >> 2) & 0x1F;
            uint32_t bit12 = (c >> 12) & 1;

            if (f2 == 0) { // C.SRLI
                if (bit12) return 0; // Reserved in RV32 (shamt[5] must be 0)
                return (0 << 25) | (shamt << 20) | (rs1 << 15) | (5 << 12) | (rs1 << 7) | 0x13;
            } else if (f2 == 1) { // C.SRAI
                if (bit12) return 0; // Reserved in RV32 (shamt[5] must be 0)
                return (0x20 << 25) | (shamt << 20) | (rs1 << 15) | (5 << 12) | (rs1 << 7) | 0x13;
            } else if (f2 == 2) { // C.ANDI
                int32_t imm = ((c >> 2) & 0x1F) | (bit12 ? 0xFFFFFFE0 : 0);
                return ((imm & 0xFFF) << 20) | (rs1 << 15) | (7 << 12) | (rs1 << 7) | 0x13;
            } else { // f2 == 3
                uint32_t rs2 = rp2();
                uint32_t f5  = (c >> 5) & 0x3;
                if (!bit12) {
                    switch (f5) {
                    case 0: return (0x20 << 25) | (rs2 << 20) | (rs1 << 15) | (0 << 12) | (rs1 << 7) | 0x33; // C.SUB
                    case 1: return (rs2 << 20) | (rs1 << 15) | (4 << 12) | (rs1 << 7) | 0x33; // C.XOR
                    case 2: return (rs2 << 20) | (rs1 << 15) | (6 << 12) | (rs1 << 7) | 0x33; // C.OR
                    case 3: return (rs2 << 20) | (rs1 << 15) | (7 << 12) | (rs1 << 7) | 0x33; // C.AND
                    }
                }
                return 0; 
            }
        }
        case 0x5: { // C.J -> jal x0, offset
            int32_t offset = get_cj_offset();
            uint32_t u = static_cast<uint32_t>(offset);
            
            // Map continuous offset to standard J-Type format: [20] [10:1] [11] [19:12]
            uint32_t j_imm_20    = (u >> 20) & 0x1;
            uint32_t j_imm_10_1  = (u >> 1)  & 0x3FF;
            uint32_t j_imm_11    = (u >> 11) & 0x1;
            uint32_t j_imm_19_12 = (u >> 12) & 0xFF;

            return (j_imm_20 << 31)    |
                   (j_imm_10_1 << 21)  |
                   (j_imm_11 << 20)    |
                   (j_imm_19_12 << 12) |
                   (0 << 7)            | // rd = x0
                   0x6F;                 // Opcode JAL
        }
        case 0x6: { // C.BEQZ -> beq rs1', x0, offset
            uint32_t rs1 = rp1();
            int32_t offset = ((c >> 3) & 0x3) << 1 |
                             ((c >> 10) & 0x3) << 3 |
                             ((c >> 2) & 1) << 5    |
                             ((c >> 5) & 0x3) << 6  |
                             ((c >> 12) & 1) << 8;
            if ((c >> 12) & 1) offset |= 0xFFFFFF00;
            
            uint32_t u = static_cast<uint32_t>(offset);
            uint32_t b = ((u >> 12) & 1) << 31 |
                         ((u >> 5) & 0x3F) << 25 |
                         (0 << 20) | (rs1 << 15) | (0 << 12) |
                         ((u >> 1) & 0xF) << 8 |
                         ((u >> 11) & 1) << 7 | 0x63;
            return b;
        }
        case 0x7: { // C.BNEZ -> bne rs1', x0, offset
            uint32_t rs1 = rp1();
            int32_t offset = ((c >> 3) & 0x3) << 1 |
                             ((c >> 10) & 0x3) << 3 |
                             ((c >> 2) & 1) << 5    |
                             ((c >> 5) & 0x3) << 6  |
                             ((c >> 12) & 1) << 8;
            if ((c >> 12) & 1) offset |= 0xFFFFFF00;
            
            uint32_t u = static_cast<uint32_t>(offset);
            uint32_t b = ((u >> 12) & 1) << 31 |
                         ((u >> 5) & 0x3F) << 25 |
                         (0 << 20) | (rs1 << 15) | (1 << 12) |
                         ((u >> 1) & 0xF) << 8 |
                         ((u >> 11) & 1) << 7 | 0x63;
            return b;
        }
        default: return 0;
        }

    case 0x2: // Quadrant 2
        switch (f3) {
        case 0x0: { // C.SLLI -> slli rd, rd, shamt
            uint32_t rd    = (c >> 7) & 0x1F;
            uint32_t shamt = (c >> 2) & 0x1F;
            uint32_t bit12 = (c >> 12) & 1;
            if (rd == 0) return 0;
            if (bit12) return 0; // Reserved in RV32 (shamt[5] must be 0)
            return (0 << 25) | (shamt << 20) | (rd << 15) | (1 << 12) | (rd << 7) | 0x13;
        }
        case 0x2: { // C.LWSP -> lw rd, offset(x2)
            uint32_t rd  = (c >> 7) & 0x1F;
            if (rd == 0) return 0;
            uint32_t imm = ((c >> 4) & 0x7) << 2  |
                           ((c >> 12) & 1) << 5   |
                           ((c >> 2) & 0x3) << 6;
            return ((imm & 0xFF) << 20) | (2 << 15) | (2 << 12) | (rd << 7) | 0x03;
        }
        case 0x4: { // C.JR, C.MV, C.EBREAK, C.JALR, C.ADD
            uint32_t rd  = (c >> 7) & 0x1F;
            uint32_t rs2 = (c >> 2) & 0x1F;
            uint32_t bit12 = (c >> 12) & 1;
            if (!bit12) {
                if (rs2 == 0) { // C.JR
                    if (rd == 0) return 0;
                    return (0 << 20) | (rd << 15) | (0 << 12) | (0 << 7) | 0x67;
                } else { // C.MV
                    return (0 << 25) | (rs2 << 20) | (0 << 15) | (0 << 12) | (rd << 7) | 0x33;
                }
            } else {
                if (rs2 == 0) {
                    if (rd == 0) { // C.EBREAK
                        return 0x00100073;
                    } else { // C.JALR
                        return (0 << 20) | (rd << 15) | (0 << 12) | (1 << 7) | 0x67;
                    }
                } else { // C.ADD
                    return (0 << 25) | (rs2 << 20) | (rd << 15) | (0 << 12) | (rd << 7) | 0x33;
                }
            }
        }
        case 0x6: { // C.SWSP -> sw rs2, offset(x2)
            uint32_t rs2 = (c >> 2) & 0x1F;
            uint32_t imm = ((c >> 9) & 0xF) << 2 |
                           ((c >> 7) & 0x3) << 6;
            uint32_t imm_hi = (imm >> 5) & 0x7F;
            uint32_t imm_lo = imm & 0x1F;
            return (imm_hi << 25) | (rs2 << 20) | (2 << 15) | (2 << 12) | (imm_lo << 7) | 0x23;
        }
        default: return 0;
        }
 
    default:
        break;
    }
 
    return 0;
}
// Returns the trap cause, or 0 if successful
uint32_t CPU::check_access(uint32_t virt, uint32_t pte, uint32_t access_type, uint32_t eff_priv) {
    bool r = (pte >> 1) & 0x1;
    bool w = (pte >> 2) & 0x1;
    bool x = (pte >> 3) & 0x1;
    bool u = (pte >> 4) & 0x1;
    
    if (((csr_file[CSR_MSTATUS] >> 19) & 1) && x) r = 1; // MXR

    // Determine specific page fault causes based on access_type
    uint32_t fault_cause = CAUSE_PAGE_FAULT_INST;
    if (access_type == 0) {
        fault_cause = CAUSE_PAGE_FAULT_LOAD;
    } else if (access_type == 1) {
        fault_cause = CAUSE_PAGE_FAULT_STORE;
    }

    if (eff_priv == 0 && u == 0) {
        return fault_cause;
    }
    if (!((csr_file[CSR_MSTATUS] >> 18) & 1) && eff_priv == 1 && u == 1) {
        return fault_cause;
    }
    
    // Check for reserved combination (R=0, W=1)
    if (!r && w) return fault_cause;
    
    if (eff_priv == 1 && u == 1 && access_type == 2) {
        return CAUSE_PAGE_FAULT_INST;
    }
    
    if (access_type == 0 && !r) return CAUSE_PAGE_FAULT_LOAD;
    if (access_type == 1 && !w) return CAUSE_PAGE_FAULT_STORE;
    if (access_type == 2 && !x) return CAUSE_PAGE_FAULT_INST;

    return 0; // 0 means Success
}

uint32_t CPU::fault_cause(uint32_t access_type) {
    switch (access_type) {
        case 0:
            // read
            return CAUSE_PAGE_FAULT_LOAD;
        case 1:
            // write
            return CAUSE_PAGE_FAULT_STORE;
        case 2:
            // execute/fetch
            return CAUSE_PAGE_FAULT_INST;
        default:
            return CAUSE_PAGE_FAULT_INST;
    }
}

CPU::Translation CPU::translate(uint32_t virtual_address, uint32_t access_type, uint32_t effective_priv) {
    uint32_t vpn[2];
    vpn[1] = (virtual_address >> 22) & 0x3FF;
    vpn[0] = (virtual_address >> 12) & 0x3FF;
    uint32_t offset = virtual_address & 0xFFF;

    // SV32 SATP: MODE=bit 31, ASID=bits 30:22, PPN=bits 21:0 (22 bits)
    uint64_t root_ppn = csr_file[CSR_SATP] & 0x3FFFFF;
    uint64_t pte_addr = (root_ppn << 12) + (vpn[1] << 2);

    for (int i = 1; i >= 0; i--) {
        // Use 64-bit pte_addr to avoid truncation, but bus->read handles 32-bit physical mapping
        uint32_t pte = bus->read<uint32_t>(static_cast<uint32_t>(pte_addr));

        // 1. If pte.v = 0, stop and raise a page-fault exception.
        if (!(pte & 1)) return {0, 0, fault_cause(access_type)};

        // 2. If pte.r = 0 and pte.w = 1, stop and raise a page-fault exception.
        if (!(pte & 2) && (pte & 4)) return {0, 0, fault_cause(access_type)};

        // 3. If pte.r = 1 or pte.x = 1, it is a leaf PTE.
        if ((pte & 2) || (pte & 8)) {
            // Check for alignment
            if (i == 1 && (pte & 0xFFC00)) return {0, 0, fault_cause(access_type)};

            // Check permissions
            uint32_t cause = check_access(virtual_address, pte, access_type, effective_priv);
            if (cause != 0) return {0, 0, cause};

            // Update A/D bits
            uint32_t new_pte = pte | 0x40; // Set A bit
            if (access_type == 1) new_pte |= 0x80; // Set D bit
            if (new_pte != pte) {
                bus->write<uint32_t>(static_cast<uint32_t>(pte_addr), new_pte);
            }

            uint64_t phys_addr;
            if (i == 1) {
                // Superpage: PPN[1] is pte[31:20], VPN[0] is virt[21:12]
                phys_addr = (static_cast<uint64_t>(pte >> 20) << 22) | (static_cast<uint64_t>(vpn[0]) << 12) | offset;
            } else {
                // 4KB page: PPN is pte[31:10]
                phys_addr = (static_cast<uint64_t>(pte >> 10) << 12) | offset;
            }
            return {phys_addr, new_pte, 0};
        } else {
            // Pointer to next level
            if (i == 0) return {0, 0, fault_cause(access_type)};
            pte_addr = (static_cast<uint64_t>(pte >> 10) << 12) + (vpn[0] << 2);
        }
    }
    return {0, 0, fault_cause(access_type)};
}

template <typename T>
T CPU::read_memory(uint32_t virt, uint32_t access_type) {
    if ((virt & (sizeof(T) - 1)) != 0) {
        T result = 0;
        for (size_t i = 0; i < sizeof(T); i++) {
            T byte_val = read_memory<uint8_t>(virt + i, access_type);
            if (trap_pending) return 0; 
            result |= (byte_val << (i * 8));
        }
        return result;
    }
    
    uint32_t effective_privilege = privilege;
    if (privilege == 3 && access_type != ACCESS_FETCH && ((csr_file[CSR_MSTATUS] >> 17) & 1)) {
        effective_privilege = (csr_file[CSR_MSTATUS] >> 11) & 3;
    }
    
    if (effective_privilege == 3 || ((csr_file[CSR_SATP] & 0x80000000) == 0)) {
        return bus->read<T>(virt);
    } else {
        uint32_t full_vpn = virt >> 12;
        uint32_t tlb_index = full_vpn & 0xFF;
        uint32_t physical_addr = 0;
        
        bool tlb_hit = tlb[tlb_index].valid && (tlb[tlb_index].vpn == full_vpn);

        if (tlb_hit && ((tlb[tlb_index].permissions & (1 << 6)) == 0)) {
            tlb_hit = false; // Force miss to set A bit
        }
        if (tlb_hit) {
            uint32_t cause = check_access(virt, tlb[tlb_index].permissions, access_type, effective_privilege);
            if (cause == 0) {
                physical_addr = (tlb[tlb_index].ppn << 12) | (virt & 0xFFF);
            } else {
                take_trap(cause, virt);
                return 0; // Adjust return for your read function
            }
        } else {
            Translation result = translate(virt, access_type, effective_privilege);
            if (result.fault_cause == 0) {
                physical_addr = result.physical_address;
                tlb[tlb_index] = {full_vpn, (uint32_t)(physical_addr >> 12), result.permissions, 1};
            } else {
                take_trap(result.fault_cause, virt);
                return 0;
            }
        }
        
        if (trap_pending) return 0;
        return bus->read<T>(physical_addr);
    }
}

template <typename T>
void CPU::write_memory(uint32_t virt, T val) {
    if ((virt & (sizeof(T) - 1)) != 0) {
        for (size_t i = 0; i < sizeof(T); i++) {
            uint8_t byte_val = (val >> (i * 8)) & 0xFF;
            write_memory<uint8_t>(virt + i, byte_val);
            if (trap_pending) return;
        }
        return;
    }
    
    reservation_valid = false;
    uint32_t effective_privilege = privilege;
    if (privilege == 3 && ((csr_file[CSR_MSTATUS] >> 17) & 1)) {
        effective_privilege = (csr_file[CSR_MSTATUS] >> 11) & 3;
    }
    
    if (effective_privilege == 3 || ((csr_file[CSR_SATP] & 0x80000000) == 0)) {
        bus->write<T>(virt, val);
        return;
    } else {
        uint32_t full_vpn = virt >> 12;
        uint32_t tlb_index = full_vpn & 0xFF;
        uint32_t physical_addr = 0;
        
        bool tlb_hit = tlb[tlb_index].valid && (tlb[tlb_index].vpn == full_vpn);

        if (tlb_hit && (((tlb[tlb_index].permissions & (1 << 6)) == 0) || ((tlb[tlb_index].permissions & (1 << 7)) == 0))) {
            tlb_hit = false; // Force miss to set A and/or D bits
        }
        if (tlb_hit) {
            uint32_t cause = check_access(virt, tlb[tlb_index].permissions, 1, effective_privilege);
            if (cause == 0) {
                physical_addr = (tlb[tlb_index].ppn << 12) | (virt & 0xFFF);
            } else {
                tlb[tlb_index].valid = false; // Invalidate stale/invalid entry
                take_trap(cause, virt);
                return; 
            }
        } else {
            Translation result = translate(virt, 1, effective_privilege);
            if (result.fault_cause == 0) {
                physical_addr = result.physical_address;
                tlb[tlb_index] = {full_vpn, (uint32_t)(physical_addr >> 12), result.permissions, 1};
            } else {
                take_trap(result.fault_cause, virt);
                return;
            }
        }
        
        if (!trap_pending) {
            bus->write<T>(physical_addr, val);
        }
    }
}
void CPU::reset(uint32_t start) {
    next_pc = start;
    for (uint32_t i = 0; i < 32; i++) {
        reg_file[i] = 0;
    }
    for (uint32_t i = 0; i < 4096; i++) {
        csr_file[i] = 0;
    }
    csr_file[CSR_MHARTID] = 0;
    csr_file[CSR_MISA] = 0x40141105; // rv32imac
    csr_file[CSR_STIMECMP] = 0xFFFFFFFF;
    csr_file[CSR_STIMECMPH] = 0xFFFFFFFF;
    privilege = 3;
    mcycle = 0;
    minstret = 0;
    flush_tlb();
}
void CPU::tick() {
    if (debug_mode) {
        dump_state();
    }
    trap_pending = false;
    is_compressed = false;
    // increment instructions executed
    mcycle++;
    pc = next_pc;
    last_instructions.push(pc);
    // update MSIP (software interrupt pending) and MTIP (timer interrupt pending) from CLINT
    uint64_t stimecmp_val = (static_cast<uint64_t>(csr_file[CSR_STIMECMPH]) << 32) | csr_file[CSR_STIMECMP];
    uint32_t stip = (bus->clint->MTIME >= stimecmp_val) ? (1 << 5) : 0;
    csr_file[CSR_MIP] = (csr_file[CSR_MIP] & ~0xAA8) | (bus->plic->MEIP << 11) | (bus->plic->SEIP << 9) | (bus->clint->MTIP << 7) | stip | (bus->clint->MSIP << 3);
    // handle traps and interrupts
    uint32_t mstatus = csr_file[CSR_MSTATUS];
    uint32_t mideleg = csr_file[CSR_MIDELEG];
    uint32_t pending = csr_file[CSR_MIP] & csr_file[CSR_MIE];
    bool m_accept = (privilege < 3) || (privilege == 3 && (mstatus & (1 << 3)));
    bool s_accept = (privilege < 1) || (privilege == 1 && (mstatus & (1 << 1)));
    // Split candidates by delegation
    uint32_t m_candidates = pending & ~mideleg;
    uint32_t s_candidates = pending & mideleg;
    // prioritize External > Software > Timer
    if (m_accept && m_candidates) {
        if (m_candidates & (1 << 11)) {
            take_trap(0x8000000B);
            return;
        }
        if (m_candidates & (1 << 3)) {
            take_trap(0x80000003);
            return;
        }
        if (m_candidates & (1 << 7)) {
            take_trap(0x80000007);
            return;
        }
    }
    if (s_accept && s_candidates) {
        if (s_candidates & (1 << 9)) {
            take_trap(0x80000009);
            return;
        }
        if (s_candidates & (1 << 1)) {
            take_trap(0x80000001);
            return;
        }
        if (s_candidates & (1 << 5)) {
            take_trap(0x80000005);
            return;
        }
    }
    is_compressed = false;
    inst_reg = read_memory<uint16_t>(pc, ACCESS_FETCH);
    if (trap_pending) return;

    if ((inst_reg & 0x3) != 0x3) {
        is_compressed = true;
        next_pc = pc + 2;  // Advance by 2 for compressed
        uint32_t compressed_inst = inst_reg & 0xFFFF;
        inst_reg = decompress(compressed_inst);
        if (inst_reg == 0) {
            take_trap(CAUSE_ILLEGALI, compressed_inst);
            return;
        }
    } else {
        uint32_t inst_high = read_memory<uint16_t>(pc + 2, ACCESS_FETCH);
        if (trap_pending) return;

        next_pc = pc + 4;  // Advance by 4 for standard 32-bit
        inst_reg = (inst_high << 16) | (inst_reg & 0xFFFF);
    }

    // Now inst_reg contains a completely clean, 32-bit uncompressed instruction
    uint32_t opcode = inst_reg & 0x7F;
    switch (opcode) {
        case OP:
            switch (funct7()) {
                case 0x01:
                    // MUL/DIV
                    switch (funct3()) {
                        case 0x0:
                            // MUL
                            set_reg(rd(), static_cast<uint32_t>(reg_file[rs1()] * reg_file[rs2()]));
                            break;
                        case 0x1:
                            // MULH
                            set_reg(rd(), static_cast<uint32_t>(static_cast<int64_t>(static_cast<int32_t>(reg_file[rs1()])) * static_cast<int64_t>(static_cast<int32_t>(reg_file[rs2()])) >> 32));
                            break;
                        case 0x2:
                            // MULHSU
                            set_reg(rd(), static_cast<uint32_t>((static_cast<int64_t>(static_cast<int32_t>(reg_file[rs1()])) * static_cast<uint64_t>(reg_file[rs2()])) >> 32));
                            break;
                        case 0x3:
                            // MULHU
                            set_reg(rd(), static_cast<uint32_t>((static_cast<uint64_t>(reg_file[rs1()]) * static_cast<uint64_t>(reg_file[rs2()])) >> 32));
                            break;
                        case 0x4:
                            // DIV
                            if (static_cast<int32_t>(reg_file[rs2()]) == 0) {
                                set_reg(rd(), 0xFFFFFFFF);
                            } else if (static_cast<int32_t>(reg_file[rs1()]) == static_cast<int32_t>(0x80000000) && static_cast<int32_t>(reg_file[rs2()]) == -1) {
                                set_reg(rd(), 0x80000000);
                            } else {
                                set_reg(rd(), static_cast<uint32_t>(static_cast<int32_t>(reg_file[rs1()]) / static_cast<int32_t>(reg_file[rs2()])));
                            }
                            break;
                        case 0x5:
                            // DIVU
                            if (reg_file[rs2()] == 0) {
                                set_reg(rd(), 0xFFFFFFFF);
                            } else {
                                set_reg(rd(), reg_file[rs1()] / reg_file[rs2()]);
                            }
                            break;
                        case 0x6:
                            // REM
                            if (static_cast<int32_t>(reg_file[rs2()]) == 0) {
                                set_reg(rd(), static_cast<int32_t>(reg_file[rs1()]));
                            } else if (static_cast<int32_t>(reg_file[rs1()]) == static_cast<int32_t>(0x80000000) && static_cast<int32_t>(reg_file[rs2()]) == -1) {
                                set_reg(rd(), 0);
                            } else {
                                set_reg(rd(), static_cast<uint32_t>(static_cast<int32_t>(reg_file[rs1()]) % static_cast<int32_t>(reg_file[rs2()])));
                            }
                            break;
                        case 0x7:
                            // REMU
                            if (reg_file[rs2()] == 0) {
                                set_reg(rd(), reg_file[rs1()]);
                            } else {
                                set_reg(rd(), reg_file[rs1()] % reg_file[rs2()]);
                            }
                            break;
                        default:
                            take_trap(CAUSE_ILLEGALI, inst_reg);
                    }
                    break;
                default:
                    switch (funct3()) {
                        case 0x0:
                            if (funct7() == 0x20) {
                                // SUB
                                set_reg(rd(), (reg_file[rs1()] - reg_file[rs2()]));
                            } else {
                                // ADD
                                set_reg(rd(), (reg_file[rs1()] + reg_file[rs2()]));
                            }
                            break;
                        case 0x1:
                            // SLL
                            set_reg(rd(), (reg_file[rs1()] << (reg_file[rs2()] & 0x1F)));
                            break;
                        case 0x2:
                            // SLT
                            set_reg(rd(), (static_cast<int32_t>(reg_file[rs1()]) < static_cast<int32_t>(reg_file[rs2()])));
                            break;
                        case 0x3:
                            // SLTU
                            set_reg(rd(), (reg_file[rs1()] < reg_file[rs2()]));
                            break;
                        case 0x4:
                            // XOR
                            set_reg(rd(), (reg_file[rs1()] ^ reg_file[rs2()]));
                            break;
                        case 0x5:
                            if (funct7() == 0x20) {
                                // SRA
                                set_reg(rd(), (static_cast<uint32_t>(static_cast<int32_t>(reg_file[rs1()]) >> (reg_file[rs2()] & 0x1F))));
                            } else {
                                // SRL
                                set_reg(rd(), (reg_file[rs1()] >> (reg_file[rs2()] & 0x1F)));
                            }
                            break;
                        case 0x6:
                            // OR
                            set_reg(rd(), (reg_file[rs1()] | reg_file[rs2()]));
                            break;
                        case 0x7:
                            // AND
                            set_reg(rd(), (reg_file[rs1()] & reg_file[rs2()]));
                            break;
                        default:
                            take_trap(CAUSE_ILLEGALI, inst_reg);
                }
            }
            break;
        case OP_IMM:
            switch (funct3()) {
                case 0x0:
                    // ADDI (No SUBI)
                    set_reg(rd(), (reg_file[rs1()] + imm_i()));
                    break;
                case 0x1:
                    // SLLI
                    set_reg(rd(), (reg_file[rs1()] << (imm_i() & 0x1F)));
                    break;
                case 0x2:
                    // SLTI
                    set_reg(rd(), (static_cast<int32_t>(reg_file[rs1()]) < imm_i()));
                    break;
                case 0x3:
                    // SLTIU
                    set_reg(rd(), (reg_file[rs1()] < static_cast<uint32_t>(imm_i())));
                    break;
                case 0x4:
                    // XORI
                    set_reg(rd(), (reg_file[rs1()] ^ imm_i()));
                    break;
                case 0x5:
                    if (funct7() == 0x20) {
                        // SRAI
                        set_reg(rd(), (static_cast<int32_t>(reg_file[rs1()]) >> (imm_i() & 0x1F)));
                    } else {
                        // SRLI
                        set_reg(rd(), (reg_file[rs1()] >> (imm_i() & 0x1F)));
                    }
                    break;
                case 0x6:
                    // ORI
                    set_reg(rd(), (reg_file[rs1()] | imm_i()));
                    break;
                case 0x7:
                    // ANDI
                    set_reg(rd(), (reg_file[rs1()] & imm_i()));
                    break;
                default:
                    take_trap(CAUSE_ILLEGALI, inst_reg);
            }
            break;
        case LOAD:
            switch (funct3()) {
                case 0x0:
                    // Load Byte (sign extend)
                    temp = read_memory<uint8_t>(reg_file[rs1()] + imm_i(), ACCESS_READ);
                    if (!trap_pending) {
                        set_reg(rd(), static_cast<uint32_t>(static_cast<int8_t>(temp)));
                    }
                    break;
                case 0x1:
                    // Load Halfword (sign extend)
                    temp = read_memory<uint16_t>(reg_file[rs1()] + imm_i(), ACCESS_READ);
                    if (!trap_pending) {
                        set_reg(rd(), static_cast<uint32_t>(static_cast<int16_t>(temp)));
                    }
                    break;
                case 0x2:
                    // Load Word (sign extend)
                    temp = read_memory<uint32_t>(reg_file[rs1()] + imm_i(), ACCESS_READ);
                    if (!trap_pending) {
                        set_reg(rd(), temp);
                    }
                    break;
                case 0x4:
                    // Load Byte (zero extend)
                    temp = read_memory<uint8_t>(reg_file[rs1()] + imm_i(), ACCESS_READ);
                    if (!trap_pending) {
                        set_reg(rd(), static_cast<uint32_t>(temp));
                    }
                    break;
                case 0x5:
                    // Load Halfword (zero extend)
                    temp = read_memory<uint16_t>(reg_file[rs1()] + imm_i(), ACCESS_READ);
                    if (!trap_pending) {
                        set_reg(rd(), static_cast<uint32_t>(temp));
                    }
                    break;
                default:
                    take_trap(CAUSE_ILLEGALI, inst_reg);
            }
            break;
        case STORE:
            switch (funct3()) {
                case 0x0:
                    // Store Byte
                    write_memory<uint8_t>(reg_file[rs1()] + imm_s(), static_cast<uint8_t>(reg_file[rs2()]));
                    break;
                case 0x1:
                    // Store Halfword
                    write_memory<uint16_t>(reg_file[rs1()] + imm_s(), static_cast<uint16_t>(reg_file[rs2()]));
                    break;
                case 0x2:
                    // Store Word
                    write_memory<uint32_t>(reg_file[rs1()] + imm_s(), reg_file[rs2()]);
                    break;
                default:
                    take_trap(CAUSE_ILLEGALI, inst_reg);
            }
            break;
        case BRANCH:
            switch (funct3()) {
                case 0x0:
                    // BEQ
                    temp = pc + imm_b();
                    if (reg_file[rs1()] == reg_file[rs2()]) {
                        if ((temp & 0x1) != 0) {
                            take_trap(CAUSE_INSTRUCTION_ALIGN, temp);
                        } else {
                            next_pc = temp;
                        }
                    }
                    break;
                case 0x1:
                    // BNE
                    temp = pc + imm_b();
                    if (reg_file[rs1()] != reg_file[rs2()]) {
                        if ((temp & 0x1) != 0) {
                            take_trap(CAUSE_INSTRUCTION_ALIGN, temp);
                        } else {
                            next_pc = temp;
                        }
                    }
                    break;
                case 0x4:
                    // BLT (signed)
                    temp = pc + imm_b();
                    if (static_cast<int32_t>(reg_file[rs1()]) < static_cast<int32_t>(reg_file[rs2()])) {
                        if ((temp & 0x1) != 0) {
                            take_trap(CAUSE_INSTRUCTION_ALIGN, temp);
                        } else {
                            next_pc = temp;
                        }
                    }
                    break;
                case 0x5:
                    // BGE (signed)
                    temp = pc + imm_b();
                    if (static_cast<int32_t>(reg_file[rs1()]) >= static_cast<int32_t>(reg_file[rs2()])) {
                        if ((temp & 0x1) != 0) {
                            take_trap(CAUSE_INSTRUCTION_ALIGN, temp);
                        } else {
                            next_pc = temp;
                        }
                    }
                    break;
                case 0x6:
                    // BLTU
                    temp = pc + imm_b();
                    if (reg_file[rs1()] < reg_file[rs2()]) {
                        if ((temp & 0x1) != 0) {
                            take_trap(CAUSE_INSTRUCTION_ALIGN, temp);
                        } else {
                            next_pc = temp;
                        }
                    }
                    break;
                case 0x7:
                    // BGEU
                    temp = pc + imm_b();
                    if (reg_file[rs1()] >= reg_file[rs2()]) {
                        if ((temp & 0x1) != 0) {
                            take_trap(CAUSE_INSTRUCTION_ALIGN, temp);
                        } else {
                            next_pc = temp;
                        }
                    }
                    break;
                default:
                    take_trap(CAUSE_ILLEGALI, inst_reg);
            }
            break;
        case JAL:
            temp = pc + imm_j();
            if ((temp & 0x1) != 0) {
                take_trap(CAUSE_INSTRUCTION_ALIGN, temp);
            } else {
                // Link to the instruction immediately following this JAL (PC + 4 or PC + 2)
                uint32_t inst_len = is_compressed ? 2 : 4;
                set_reg(rd(), pc + inst_len); 
                next_pc = temp;
            }
            break;

        case JALR:
            // Note: rs1 register fetch must happen before we modify any registers
            temp = (reg_file[rs1()] + imm_i()) & ~1;
            if ((temp & 0x1) != 0) {
                take_trap(CAUSE_INSTRUCTION_ALIGN, temp);
            } else {
                // Link to the instruction immediately following this JALR.
                // If this JALR was decompressed from a 16-bit instruction, use pc + 2.
                // If it was a native 32-bit JALR, use pc + 4.
                uint32_t inst_len = is_compressed ? 2 : 4; 
                set_reg(rd(), pc + inst_len);
                next_pc = temp;
            }
            break;
        case LUI:
            // imm_u already shifted
            set_reg(rd(), imm_u());
            break;
        case AUIPC:
            // imm_u already shifted
            set_reg(rd(), pc + imm_u());
            break;
        case SYSTEM:
            switch (funct3()) {
                case 0x0:
                    // ECALL/EBREAK/WFI/SRET/MRET/SFENCE.VMA
                    if (funct7() == 0x09) {
                        // SFENCE.VMA
                        if (privilege > 0) {
                            if ((privilege == 1) && (((csr_file[CSR_MSTATUS] >> 20) & 1)) == 1) {
                                take_trap(CAUSE_ILLEGALI, inst_reg);
                            } else {
                                flush_tlb();
                            }
                        } else {
                            take_trap(CAUSE_ILLEGALI, inst_reg);
                        }
                        break;
                    } else {
                        switch(imm_i()) {
                            case 0x000:
                                // ECALL
                                switch (privilege) {
                                    case 3:
                                        take_trap(CAUSE_ECALL_M, 0);
                                        break;
                                    case 1:
                                        take_trap(CAUSE_ECALL_S, 0);
                                        break;
                                    case 0:
                                        take_trap(CAUSE_ECALL_U, 0);
                                        break;
                                    default:
                                        take_trap(CAUSE_ILLEGALI, inst_reg);
                                }
                                break;
                            case 0x001:
                                // EBREAK
                                take_trap(CAUSE_EBREAK, 0);
                                break;
                            case 0x105:
                                // WFI (Wait For Interrupt) - Implement as NOP
                                break;
                            case 0x102:
                                // SRET
                                if (privilege == 0 || (privilege == 1 && ((csr_file[CSR_MSTATUS] >> 22) & 1) == 1)) {
                                    take_trap(CAUSE_ILLEGALI, inst_reg);
                                    break;
                                }
                                next_pc = csr_file[CSR_SEPC];
                                privilege = (csr_file[CSR_MSTATUS] >> 8) & 1;
                                // mstatus.SIE = mstatus.SPIE; mstatus.SPIE = 1; mstatus.SPP = 0
                                csr_file[CSR_MSTATUS] = (csr_file[CSR_MSTATUS] & ~(1U << 1)) | (((csr_file[CSR_MSTATUS] >> 5) & 1U) << 1);
                                csr_file[CSR_MSTATUS] |= (1U << 5);
                                csr_file[CSR_MSTATUS] &= ~(1U << 8);
                                break;
                            case 0x302:
                                // MRET
                                if (privilege < 3) {
                                    take_trap(CAUSE_ILLEGALI, inst_reg);
                                    break;
                                }
                                next_pc = csr_file[CSR_MEPC];
                                privilege = (csr_file[CSR_MSTATUS] >> 11) & 3;
                                // mstatus.MIE = mstatus.MPIE; mstatus.MPIE = 1; mstatus.MPP = 0
                                csr_file[CSR_MSTATUS] = (csr_file[CSR_MSTATUS] & ~(1U << 3)) | (((csr_file[CSR_MSTATUS] >> 7) & 1U) << 3);
                                csr_file[CSR_MSTATUS] |= (1U << 7);
                                csr_file[CSR_MSTATUS] &= ~(3U << 11);
                                // mstatus.MPRV is cleared if returning to less than M-mode
                                if (privilege < 3) {
                                    csr_file[CSR_MSTATUS] &= ~(1U << 17);
                                }
                                break;
                            default:
                                take_trap(CAUSE_ILLEGALI, inst_reg);
                                break;
                        }
                    }
                    break;
                case 0x1:
                    // CSRRW
                    temp = get_csr(csr_addr());
                    set_csr(csr_addr(), reg_file[rs1()]);
                    set_reg(rd(), temp);
                    break;
                case 0x2:
                    // CSRRS
                    temp = get_csr(csr_addr());
                    if (rs1() != 0) {
                        set_csr(csr_addr(), temp | reg_file[rs1()]);
                    }
                    set_reg(rd(), temp);
                    break;
                case 0x3:
                    // CSRRC
                    temp = get_csr(csr_addr());
                    if (rs1() != 0) {
                        set_csr(csr_addr(), temp & ~reg_file[rs1()]);
                    }
                    set_reg(rd(), temp);
                    break;
                case 0x5:
                    // CSRRWI
                    temp = get_csr(csr_addr());
                    set_csr(csr_addr(), rs1()); 
                    set_reg(rd(), temp);
                    break;
                case 0x6:
                    // CSRRSI
                    temp = get_csr(csr_addr());
                    if (rs1() != 0) {
                        set_csr(csr_addr(), temp | rs1());
                    }
                    set_reg(rd(), temp);
                    break;
                case 0x7:
                    // CSRRCI
                    temp = get_csr(csr_addr());
                    if (rs1() != 0) {
                        set_csr(csr_addr(), temp & ~rs1());
                    }
                    set_reg(rd(), temp);
                    break;
                default:
                    take_trap(CAUSE_ILLEGALI, inst_reg);
            }
            break;
        case ATOMIC:
            if ((reg_file[rs1()] & 0b11) != 0) {
                set_csr(CSR_MEPC, pc);
                if (funct5() == 0x02) {
                    take_trap(CAUSE_LOAD_ALIGN);
                } else {
                    take_trap(CAUSE_STORE_ALIGN);
                }
                break;
            }
            switch (funct5()) {
                case 0x00:
                    // AMOADD.W
                    reservation_valid = false;
                    temp = read_memory<uint32_t>(reg_file[rs1()], ACCESS_READ);
                    if (!trap_pending) {
                        write_memory<uint32_t>(reg_file[rs1()], temp + reg_file[rs2()]);
                        set_reg(rd(), temp);
                    }
                    break;
                case 0x01:
                    // AMOSWAP.W
                    reservation_valid = false;
                    temp = read_memory<uint32_t>(reg_file[rs1()], ACCESS_READ);
                    if (!trap_pending) {
                        write_memory<uint32_t>(reg_file[rs1()], reg_file[rs2()]);
                        set_reg(rd(), temp);
                    }
                    break;
                case 0x02: {
                    // LR.W
                    temp = reg_file[rs1()];
                    uint32_t val = read_memory<uint32_t>(temp, ACCESS_READ);
                    if (trap_pending) return; // Faulted during standard read
                    
                    set_reg(rd(), val);

                    // Calculate effective privilege to see if MMU is bypassed
                    uint32_t eff_priv_lr = privilege;
                    if (privilege == 3 && ((csr_file[CSR_MSTATUS] >> 17) & 1)) {
                        eff_priv_lr = (csr_file[CSR_MSTATUS] >> 11) & 3;
                    }

                    // Determine reservation physical address
                    if (eff_priv_lr == 3 || ((csr_file[CSR_SATP] & 0x80000000) == 0)) {
                        reservation_addr = temp; // MMU Off: Physical == Virtual
                    } else {
                        Translation result = translate(temp, ACCESS_READ, eff_priv_lr);
                        if (result.fault_cause != 0) {
                            take_trap(result.fault_cause, temp);
                            return;
                        }
                        reservation_addr = result.physical_address;
                    }
                    
                    reservation_valid = true;
                    break;
                }
                case 0x03: {
                    // SC.W
                    uint32_t vaddr = reg_file[rs1()];
                    uint32_t phys_addr = vaddr;

                    // Calculate effective privilege
                    uint32_t eff_priv_sc = privilege;
                    if (privilege == 3 && ((csr_file[CSR_MSTATUS] >> 17) & 1)) {
                        eff_priv_sc = (csr_file[CSR_MSTATUS] >> 11) & 3;
                    }

                    // Determine physical address of the store conditional
                    if (eff_priv_sc != 3 && ((csr_file[CSR_SATP] & 0x80000000) != 0)) {
                        Translation result = translate(vaddr, ACCESS_WRITE, eff_priv_sc);
                        if (result.fault_cause != 0) {
                            take_trap(result.fault_cause, vaddr);
                            return;
                        }
                        phys_addr = result.physical_address;
                    }

                    // Check reservation
                    if (reservation_valid && phys_addr == reservation_addr) {
                        write_memory<uint32_t>(vaddr, reg_file[rs2()]);
                        if (!trap_pending) {
                            reservation_addr = 0xFFFFFFFF;
                            set_reg(rd(), 0); // Success
                        }
                    } else {
                        set_reg(rd(), 1); // Failure
                    }
                    reservation_valid = false; // Always clear reservation on SC
                    break;
                }
                case 0x04:
                    // AMOXOR.W
                    reservation_valid = false;
                    temp = read_memory<uint32_t>(reg_file[rs1()], ACCESS_READ);
                    if (!trap_pending) {
                        write_memory<uint32_t>(reg_file[rs1()], temp ^ reg_file[rs2()]);
                        set_reg(rd(), temp);
                    }
                    break;
                case 0x08:
                    // AMOOR.W
                    reservation_valid = false;
                    temp = read_memory<uint32_t>(reg_file[rs1()], ACCESS_READ);
                    if (!trap_pending) {
                        write_memory<uint32_t>(reg_file[rs1()], temp | reg_file[rs2()]);
                        set_reg(rd(), temp);
                    }
                    break;
                case 0x0C:
                    // AMOAND.W
                    reservation_valid = false;
                    temp = read_memory<uint32_t>(reg_file[rs1()], ACCESS_READ);
                    if (!trap_pending) {
                        write_memory<uint32_t>(reg_file[rs1()], temp & reg_file[rs2()]);
                        set_reg(rd(), temp);
                    }
                    break;
                case 0x10:
                    // AMOMIN.W
                    reservation_valid = false;
                    temp = read_memory<uint32_t>(reg_file[rs1()], ACCESS_READ);
                    if (!trap_pending) {
                        write_memory<uint32_t>(reg_file[rs1()], std::min(static_cast<int32_t>(temp), static_cast<int32_t>(reg_file[rs2()])));
                        set_reg(rd(), temp);
                    }
                    break;
                case 0x14:
                    // AMOMAX.W
                    reservation_valid = false;
                    temp = read_memory<uint32_t>(reg_file[rs1()], ACCESS_READ);
                    if (!trap_pending) {
                        write_memory<uint32_t>(reg_file[rs1()], std::max(static_cast<int32_t>(temp), static_cast<int32_t>(reg_file[rs2()])));
                        set_reg(rd(), temp);
                    }
                    break;
                case 0x18:
                    // AMOMINU.W
                    reservation_valid = false;
                    temp = read_memory<uint32_t>(reg_file[rs1()], ACCESS_READ);
                    if (!trap_pending) {
                        write_memory<uint32_t>(reg_file[rs1()], std::min(temp, reg_file[rs2()]));
                        set_reg(rd(), temp);
                    }
                    break;
                case 0x1C:
                    // AMOMAXU.W
                    reservation_valid = false;
                    temp = read_memory<uint32_t>(reg_file[rs1()], ACCESS_READ);
                    if (!trap_pending) {
                        write_memory<uint32_t>(reg_file[rs1()], std::max(temp, reg_file[rs2()]));
                        set_reg(rd(), temp);
                    }
                    break;
                default:
                    take_trap(CAUSE_ILLEGALI, inst_reg);
            }
            break;
        case MISC_MEM:
            switch (funct3()) {
                case 0x0:
                    // FENCE
                    break;
                case 0x1:
                    // FENCE.I
                    break;
                default:
                    take_trap(CAUSE_ILLEGALI, inst_reg);
            }
            break;
        default:
            take_trap(CAUSE_ILLEGALI, inst_reg);
    }
    minstret++;
}

void CPU::dump_state() {
    printf("PC: %08x | INST: %08x | MODE: %d\n", pc, inst_reg, privilege);
    // Print first 8 registers for brevity
    // for(int i = 0; i < 32; i++) {
    //     printf("x%d: %08x ", i, reg_file[i]);
    // }
    // printf("\n");
}
