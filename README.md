# picoSoC

A small system-on-chip for the Tang Nano 20K (Gowin GW2AR-18, 27 MHz): a
[PicoRV32](https://github.com/YosysHQ/picorv32) CPU (RV32I), a bootloader in ROM, RAM, LEDs,
a UART and an SPI master for the on-board flash. The FPGA is programmed once; C programs are
loaded into RAM over UART without resynthesis, or started from the SPI flash at power-up.

```
PicoRV32 ──bus──┬── Boot ROM 4 KB   0x0000_0000  bootloader
                ├── RAM 32 KB       0x8000_0000  program
                ├── LEDs            0x1000_0000
                ├── UART 115200     0x2000_0000
                └── SPI master      0x3000_0000  on-board flash
```

Registers and memory map: [`doc/mmio.md`](doc/mmio.md). Boot protocol: [`doc/bootloader.md`](doc/bootloader.md).

## Status

- Working on the board: loading programs over UART, LEDs, reading the SPI flash, starting a program from flash.
- The project is complete as a hand-built SoC; ideas for later are listed under [Future work](#future-work).
- Running Doom moves to a separate LiteX-based project.

## Requirements

- [oss-cad-suite](https://github.com/YosysHQ/oss-cad-suite-build): yosys with the slang plugin, nextpnr-himbaechel, gowin_pack, openFPGALoader, Verilator 5 (iverilog optional).
- `riscv64-unknown-elf-gcc` with the `rv32i/ilp32` multilib. No C library is needed.
- Python 3 with `pyserial` (`/usr/bin/python3` by default, see `PYTHON` in the `Makefile`).

Before building, run `source ~/fpga/oss-cad-suite/environment` so that all tools come from the same release.

## Commands

| Command | What it does |
|---|---|
| `make` | build the bitstream `top.fs` with the bootloader `fw/boot.hex` inside |
| `make prog` | load the bitstream into FPGA SRAM (lost on power-off) |
| `make load` | build `fw/main.c`, load it over UART, then open a terminal (exit with `Ctrl+]`) |
| `make load APP=spi_flash_test` | the same for `fw/spi_flash_test.c` |
| `make flash APP=<name>` | write `fw/<name>.img` (header + program) to the SPI flash at `0x500000` |
| `make prog-flash` | write the bitstream to the flash, so the FPGA configures itself at power-up |
| `make tests` | simulation with Verilator (`make tests SIM=iverilog` for Icarus): `tb_uart`, `tb_boot` (UART loading, line quiet before `>`), `tb_spi` (SoC + flash model), `tb_flash` (boot from flash) |
| `make clean` | remove build artifacts |

The UART port defaults to `/dev/ttyUSB1`; override it with `make load PORT=/dev/ttyUSBx`.

## Writing a program

1. Create `fw/<name>.c` with a `main` function. `#include <peripherals.h>` gives the register
   definitions and helpers for the UART, LEDs, delays and reading the SPI flash (`fw/include/peripherals.h`,
   linked into every program; unused functions are dropped). Registers are described in `doc/mmio.md`.
2. Run `make prog` (once after power-up), then `make load APP=<name>`.

## Booting

After reset the bootloader prints `>` and waits 1 s for a UART frame (`make load`). If the line
stays quiet, it reads an image from the flash at `0x500000` and checks it:

| Message | Meaning |
|---|---|
| `flash: boot` | image valid, copied to RAM, jumping to `0x8000_0000` |
| `flash: empty` | the flash reads all `FF` there |
| `flash: no image` | wrong magic |
| `flash: bad header` | header CRC mismatch |
| `flash: bad size` | load address or length out of range |
| `flash: bad crc` | data CRC mismatch |

After an error it prints `>` again and waits for UART without a timeout. The image is a 20-byte
header (magic `PSOC`, load address, length, data CRC32, header CRC32, little-endian) followed by
the program; `tools/mkimg.py` builds it from `fw/<name>.bin`.

To run a program without a PC:

1. `make prog-flash`: the bitstream goes to the start of the flash (once).
2. `make flash APP=<name>`: the program image goes to `0x500000`.
3. Power-cycle the board. The program starts after about 1 s.

The flash is written from the PC over JTAG only. Programs on the CPU only read it: do not use
write or erase commands, the same chip holds the bitstream.

## Program memory

Programs are linked at `0x8000_0000` (`fw/app.ld`) and must not exceed 30 KB.
`fw/crt0.S` sets up the stack and clears `.bss`. Returning from `main` restarts the bootloader.
There is no `printf` or `string.h`. The build uses `-nostdlib` without `-lgcc`, so code that needs
multiplication or division (`__mulsi3`, `__divsi3`) does not link yet.

## Layout

```
rtl/    soc.sv (bus, decoder, reset), uart.sv, spi.sv, ram.sv, rom.sv, picorv32.v
fw/     bootloader (boot.S, boot.c, boot.ld), crt0.S and app.ld for programs, the programs
test/   testbenches and the SPI flash model
tools/  load.py: UART loader and terminal; mkimg.py: flash image
doc/    memory map and bootloader protocol
```

`gowin_pack` is called with `--mspi_as_gpio`: without this flag the configuration flash pins
are not available to the design after the FPGA has loaded.

## Future work

Ideas, not plans. Everything stays hand-written, without SoC frameworks.

- **SDRAM controller** for the 8 MB SDRAM inside the GW2AR package, as a separate memory region
  (for example `0x4000_0000`). The bootloader and its stack stay in BSRAM, so a memory test
  can run from the bootloader and report over UART.
- **Timer and interrupts**: a cycle timer with a compare register and the PicoRV32 IRQ
  interface, so programs stop busy-waiting on `rdcycle`.
- **HDMI output**: a small framebuffer or text mode in BSRAM.
- **Multiplication and division**: enable `ENABLE_MUL`/`ENABLE_DIV` (with `-march=rv32im`)
  or link `libgcc`.
- **Bus errors**: decide what an access to an unmapped address should do in hardware
  (today the CPU gets `mem_ready` and 0).
