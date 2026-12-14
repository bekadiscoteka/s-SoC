# picoSoC

A small system-on-chip for the Tang Nano 20K (Gowin GW2AR-18, 27 MHz): a
[PicoRV32](https://github.com/YosysHQ/picorv32) CPU (RV32I), a bootloader in ROM, RAM, LEDs,
a UART and an SPI master for the on-board flash. The FPGA is programmed once; C programs are
loaded into RAM over UART without resynthesis.

```
PicoRV32 ──bus──┬── Boot ROM 4 KB   0x0000_0000  bootloader
                ├── RAM 32 KB       0x8000_0000  program
                ├── LEDs            0x1000_0000
                ├── UART 115200     0x2000_0000
                └── SPI master      0x3000_0000  on-board flash
```

Registers and memory map: [`doc/mmio.md`](doc/mmio.md). Boot protocol: [`doc/bootloader.md`](doc/bootloader.md).

## Status

- Working on the board: loading programs over UART, LEDs, reading the SPI flash (JEDEC ID, command `0x03`).
- In progress: starting a program from flash without a PC.
- Next: 8 MB SDRAM, then VexRiscv with a cache.

## Requirements

- [oss-cad-suite](https://github.com/YosysHQ/oss-cad-suite-build): yosys with the slang plugin, nextpnr-himbaechel, gowin_pack, openFPGALoader, iverilog.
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
| `make tests` | simulation: `tb_uart`, `tb_boot` (UART loading), `tb_spi` (SoC + flash model) |
| `make clean` | remove build artifacts |

The UART port defaults to `/dev/ttyUSB1`; override it with `make load PORT=/dev/ttyUSBx`.

## Writing a program

1. Create `fw/<name>.c` with a `main` function. Device registers are described in `doc/mmio.md`.
2. Run `make prog` (once after power-up), then `make load APP=<name>`.

Programs are linked at `0x8000_0000` (`fw/app.ld`) and must not exceed 30 KB.
`fw/crt0.S` sets up the stack and clears `.bss`. Returning from `main` restarts the bootloader.
There is no `printf` or `string.h`. The build uses `-nostdlib` without `-lgcc`, so code that needs
multiplication or division (`__mulsi3`, `__divsi3`) does not link yet.

## Layout

```
rtl/    soc.sv (bus, decoder, reset), uart.sv, spi.sv, ram.sv, rom.sv, picorv32.v
fw/     bootloader (boot.S, boot.c, boot.ld), crt0.S and app.ld for programs, the programs
test/   testbenches and the SPI flash model
tools/  load.py: UART loader and terminal
doc/    memory map and bootloader protocol
```

`gowin_pack` is called with `--mspi_as_gpio`: without this flag the configuration flash pins
are not available to the design after the FPGA has loaded. The flash holds the bitstream, so
programs only read it. Do not use write or erase commands.
