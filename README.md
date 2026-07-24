## Custom RV32IMAC RISC-V Emulator

A lightweight, high-performance (ish) 32-bit RISC-V (RV32IMAC) System Emulator written in C++. Designed to run full Linux distributions (like Buildroot-generated root filesystems) using OpenSBI, with peripheral support including MMIO VirtIO devices, a framebuffer display, UART, PLIC, and CLINT.

## Key Features

- CPU Core (RV32IMAC):
  - Full support for Base Integer Instructions (I), Integer Multiplication/Division (M), Atomic Instructions (A), and Compressed Instructions (C).
  - RISC-V Privilege Modes: Machine Mode (M-mode), Supervisor Mode (S-mode), and User Mode (U-mode).
  - Sv32 Virtual Memory System with Page Table Walking and Translation Lookaside Buffer (TLB) caching.
- System Peripherals & MMIO:
  - UART (NS16550A): Full serial console output and keyboard input.
  - CLINT (Core Local Interruptor): Real-time counter (mtime) and timer interrupts (mtimecmp).
  - PLIC (Platform-Level Interrupt Controller): External interrupt routing for peripherals.
  - VirtIO-Block Device (virtio-blk): Persistent block storage support (ext2/ext3/ext4).
  - VirtIO-Keyboard (virtio-input): Evdev-based input handling.
  - Simple Framebuffer Display: 640x480 pixel color display rendered via SDL2.
- High Performance:
  - Fast-path memory routing for RAM operations.
  - Cross-module Link-Time Optimization (LTO) support via CMake.

## System Architecture

+-----------------------------------------------------------------------+
|                            RISC-V CPU Core                            |
|                      (RV32IMAC + Sv32 MMU + Privilege)                |
+-----------------------------------+-----------------------------------+
|
v
+-----------------------------------+-----------------------------------+
|                             System Bus                                |
+-------+----------------+-------------------+---------------+----------+
|                |                   |               |
v                v                   v               v
+--------------+ +--------------+   +---------------+ +---------------+
|  RAM (256MB) | | CLINT / PLIC |   |  UART16550A   | | Framebuffer   |
+--------------+ +--------------+   +---------------+ | (640x480 SDL2)|
                                                      +---------------+
|
v
+----------------+
|   VirtIO-Blk   |
|  (rootfs.ext2) |
+----------------+


## Requirements

### Host Dependencies

* C++ Compiler: g++ (10+) or clang++ supporting C++20.
* Build System: CMake (>= 3.16) and make / ninja.
* Graphics Library: SDL2 (libsdl2-dev on Debian/Ubuntu, sdl2 on Arch/CachyOS).
* Device Tree Compiler: dtc (device-tree-compiler).

On Arch / CachyOS:

> sudo pacman -S cmake make gcc sdl2 device-tree-compiler

On Ubuntu / Debian:

> sudo apt update
> sudo apt install cmake build-essential libsdl2-dev device-tree-compiler


## Building the Emulator

### 1. Build the Executable

Run CMake in Release mode to enable -O3, -march=native, and Link-Time Optimization (LTO):

# Generate build files in build/
cmake -B build -DCMAKE_BUILD_TYPE=Release

# Compile using all CPU cores
cmake --build build -j$(nproc)



The resulting binary will be emulator.elf.

### 2. Compile the Device Tree

If you modify device_tree/devices.dts, recompile the Device Tree Blob (DTB):

> dtc -I dts -O dtb -o device_tree/devices.dtb device_tree/devices.dts


## Usage

Launch the emulator by passing your bootloader/kernel payload, compiled Device Tree, and root file system disk image:

emulator.elf buildroot/output/images/Image device_tree/devices.dtb
  
(will be adding more CLI features and config in the future)


### Kernel Command Line Requirements (devices.dts)

To boot directly off the VirtIO block device without an initramfs, ensure your Device Tree specifies root=/dev/vda:

chosen {
    bootargs = "earlycon=sbi console=ttyS0 console=tty1 root=/dev/vda rootwait rw init=/sbin/init";
    stdout-path = "/soc/serial@10000000";
};


## How It Works

1. Reset & Boot: Upon power-on, the CPU initializes PC to 0x80000000 (RAM base), loads the OpenSBI firmware / kernel binary, and passes the DTB pointer in general purpose register a1.
2. Instruction Pipeline:
* Fetch: Instructions are fetched from memory using the current privilege mode (M/S/U) and Sv32 virtual-to-physical address translation.
* Decode & Execute: Compressed instructions (16-bit RVC) are expanded or executed directly alongside standard 32-bit instructions.


3. Interrupt Handling:
* CLINT handles timer ticks and soft interrupts.
* PLIC handles hardware interrupts triggered by the UART or VirtIO block ring buffers.


4. I/O Subsystem:
* Reads/writes to memory addresses outside RAM (e.g., 0x10000000 - 0x1FFFFFFF) are intercepted by the Bus class and routed to the corresponding MMIO peripheral.


License? what license? just copy whatever you want
