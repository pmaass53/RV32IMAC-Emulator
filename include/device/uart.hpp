#ifndef UART_HPP
#define UART_HPP

#include <cstdint>
#include <cstdio>
#include <queue>

#include "include/device/plic.hpp"

class UART {
public:
    static constexpr uint32_t RBR_THR = 0;
    static constexpr uint32_t IER     = 1;
    static constexpr uint32_t IIR_FCR = 2;
    static constexpr uint32_t LCR     = 3;
    static constexpr uint32_t MCR     = 4;
    static constexpr uint32_t LSR     = 5;
    static constexpr uint32_t MSR     = 6;
    static constexpr uint32_t SCR     = 7;

private:
    PLIC *plic;

    uint8_t dll = 1;
    uint8_t dlm = 0;

    uint8_t ier = 0;
    uint8_t lcr = 0x03; 
    uint8_t mcr = 0;
    uint8_t msr = 0;
    uint8_t scr = 0;

    bool fifo_enabled = false;
    std::queue<uint8_t> rx_fifo;
    static constexpr size_t FIFO_SIZE = 16;

    // --- SEPARATED TRANSMITTER STATES ---
    bool thr_empty = true; // Physical state of hardware line (LSR)
    bool thr_ip    = false;// Edge-triggered Interrupt Pending flag (IIR)

    bool verbose = false;

public:
    UART(PLIC *plic) : plic(plic) {
        reset();
    }

    const char *iir_name(uint8_t iir) const {
        switch (iir & 0x0F) {
            case 0x01: return "NONE";
            case 0x02: return "THRE";
            case 0x04: return "RX";
            case 0x06: return "LINE";
            case 0x0C: return "TIMEOUT";
            default:   return "UNKNOWN";
        }
    }
    void dump_state(const char *reason) {
        if (!verbose)
            return;

        uint8_t lsr = get_lsr();
        uint8_t iir = peek_iir();

        printf(
            "[UART] %-18s "
            "IER=%02x LCR=%02x MCR=%02x "
            "LSR=%02x IIR=%02x(%s) "
            "DLL=%02x DLM=%02x "
            "RX=%zu THR_EMPTY=%d THR_IP=%d FIFO=%d\n",
            reason,
            ier,
            lcr,
            mcr,
            lsr,
            iir,
            iir_name(iir),
            dll,
            dlm,
            rx_fifo.size(),
            thr_empty,
            thr_ip,
            fifo_enabled
        );
    }
    void reset() {
        dll = 1;
        dlm = 0;
        ier = 0;
        lcr = 0x03; 
        mcr = 0;
        msr = 0x10; 
        scr = 0;
        fifo_enabled = false;
        thr_empty = true;
        thr_ip = false; // Reset interrupt line
        while (!rx_fifo.empty()) {
            rx_fifo.pop();
        }
        update_interrupt();
    }

    void set_verbose(bool v) { 
        verbose = v; 
    }

private:
    uint8_t get_lsr() {
        uint8_t value = 0;

        if (!rx_fifo.empty()) {
            value |= 0x01; // DR
        }

        if (thr_empty) {
            value |= 0x20; // THRE
            value |= 0x40; // TEMT
        }

        return value;
    }

    uint8_t peek_iir() const {
        uint8_t iir_val = 0;
        if (fifo_enabled) {
            iir_val |= 0xC0; 
        }

        // Priority 1: Receiver Data Available (RDA)
        if ((ier & 0x01) && !rx_fifo.empty()) {
            return iir_val | 0x04;
        }

        // Priority 2: Transmitter Holding Register Empty Interrupt (THRI)
        if ((ier & 0x02) && thr_ip) {
            return iir_val | 0x02;
        }

        return iir_val | 0x01; // No interrupt pending
    }

    void update_interrupt() {
        uint8_t current_iir = peek_iir();

        if (verbose) {
            printf(
                "[UART] update_interrupt "
                "IIR=%02x(%s) "
                "RX=%zu "
                "IER=%02x "
                "LSR=%02x "
                "thr_empty=%d "
                "thr_ip=%d\n",
                current_iir,
                iir_name(current_iir),
                rx_fifo.size(),
                ier,
                get_lsr(),
                thr_empty,
                thr_ip
            );
        }

        if ((current_iir & 1) == 0) {
            if (verbose)
                printf("[UART] --> set_pending(%u)\n", PLIC::ID_UART);
            plic->set_pending(PLIC::ID_UART);
        } else {
            if (verbose)
                printf("[UART] --> clear_pending(%u)\n", PLIC::ID_UART);
            plic->clear_pending(PLIC::ID_UART);
        }
    }

public:
    void write_reg(uint32_t offset, uint32_t value) {
        uint32_t reg = offset & 0x7;
        uint8_t val = static_cast<uint8_t>(value & 0xFF);
        bool dlab = (lcr & 0x80) != 0;

        if (verbose) {
            std::printf("UART WRITE offset=%02x raw_value=%08x (masked=%02x)\n", offset, value, val);
        }

        switch (reg) {
            case RBR_THR:
                if (dlab) {
                    dll = val;
                } else {
                    if (mcr & 0x10) { 
                        rx_push(val);
                    } else {
                        std::putchar(val);
                        std::fflush(stdout);
                    }

                    // WORKAROUND: Keep physical status accurate, but do not aggressively 
                    // hammer the PLIC line high during print sequences.
                    thr_empty = true; 
                    thr_ip = false; 
                    update_interrupt();
                }
                break;
            case IER:
                if (dlab) {
                    dlm = val;
                } else {
                    // Enforce native 16550 behavior: Toggling IER clears or alters the 
                    // pending THRE latch state rather than aggressively forcing an interrupt.
                    if (verbose) {
                        printf(
                            "[UART] IER %02x -> %02x\n",
                            ier,
                            val
                        );
                    }
                    ier = val & 0x0F; 
                    
                    // Clear the pending latch if THRE interrupt is disabled, 
                    // and do NOT blindly force thr_ip to true here.
                    if (!(ier & 0x02)) {
                        thr_ip = false; 
                    }
                    
                    update_interrupt();
                }
                break;

            case IIR_FCR:
                fifo_enabled = (val & 0x01) != 0;

                if (val & 0x02) {
                    while (!rx_fifo.empty()) {
                        rx_fifo.pop();
                    }
                }
                
                if (val & 0x04) {
                    thr_empty = true;
                    thr_ip = true; // Clearing the TX pipeline triggers a TX edge interrupt
                }
                update_interrupt();
                break;

            case LCR:
                lcr = val;
                break;

            case MCR:
                mcr = val;
                update_interrupt(); 
                if (verbose) {
                    printf(
                        "[UART] MCR %02x -> %02x "
                        "(DTR=%d RTS=%d OUT1=%d OUT2=%d LOOP=%d)\n",
                        mcr,
                        val,
                        !!(val & 1),
                        !!(val & 2),
                        !!(val & 4),
                        !!(val & 8),
                        !!(val & 16)
                    );
                }
                break;

            case MSR:
                break;

            case SCR:
                scr = val;
                break;
        }
    }

    uint32_t read_reg(uint32_t offset) {
        if (verbose) {
            std::printf("UART READ offset=%02x\n", offset);
        }
        uint32_t reg = offset & 0x7;
        bool dlab = (lcr & 0x80) != 0;

        switch (reg) {
            case RBR_THR:
                if (dlab) {
                    return dll;
                }

                if (rx_fifo.empty()) {
                    return 0;
                }

                {
                    uint8_t value = rx_fifo.front();

                    if (verbose) {
                        printf(
                            "[UART] RBR read '%c' (%02x) fifo_before=%zu\n",
                            (value >= 32 && value < 127) ? value : '.',
                            value,
                            rx_fifo.size()
                        );
                    }

                    rx_fifo.pop();

                    if (verbose) {
                        printf(
                            "[UART] fifo_after=%zu\n",
                            rx_fifo.size()
                        );
                    }
                    update_interrupt(); 
                    return value;
                }

            case IER:
                if (dlab) return dlm;
                return ier;

            case IIR_FCR:
                {
                    uint8_t value = peek_iir();
                    if (verbose) {
                        printf(
                            "[UART] IIR read -> %02x (%s)\n",
                            value,
                            iir_name(value)
                        );
                    }
                    
                    // Clear ONLY the pending interrupt flag, leaving physical LSR line intact
                    if ((value & 0x0F) == 0x02) {
                        thr_ip = false;
                        update_interrupt(); 
                    }
                    return value;
                }

            case LCR: return lcr;
            case MCR: return mcr;
            case LSR:
                {
                    uint8_t lsr = get_lsr();

                    if (verbose) {
                        printf(
                            "[UART] LSR read -> %02x "
                            "(DR=%d THRE=%d TEMT=%d)\n",
                            lsr,
                            !!(lsr & 1),
                            !!(lsr & 0x20),
                            !!(lsr & 0x40)
                        );
                    }

                    return lsr;
                }

            case MSR:
                if (mcr & 0x10) {
                    uint8_t cts = (mcr & 0x02) ? 0x10 : 0; 
                    uint8_t dsr = (mcr & 0x01) ? 0x20 : 0; 
                    uint8_t ri  = (mcr & 0x04) ? 0x40 : 0; 
                    uint8_t dcd = (mcr & 0x08) ? 0x80 : 0; 
                    return dcd | ri | dsr | cts;
                }
                return 0xB0;

            case SCR:
                return scr;
        }

        return 0;
    }

    void rx_push(uint8_t c) {
        size_t limit = fifo_enabled ? FIFO_SIZE : 1;
        if (!fifo_enabled && !rx_fifo.empty()) {
            rx_fifo.pop();
        }

        if (rx_fifo.size() < limit) {
            rx_fifo.push(c);
        }
        update_interrupt();
    }
};

#endif
