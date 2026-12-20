# picoSoC memory map and MMIO

[Русский](mmio.ru.md)

The source of truth is the decoder in `rtl/soc.sv`. If this document disagrees with it, the code is right.

## Decoder

A device is selected by the top 4 address bits (`mem_addr[31:28]`). Within its segment a device
either uses or ignores the remaining bits, so every device repeats (aliases) across its whole
256 MB segment.

| Segment | Device | Bits used | Repeats every |
|---|---|---|---|
| `0x0xxx_xxxx` | Boot ROM 4 KB | `[11:2]` | 4 KB |
| `0x1xxx_xxxx` | LEDs | none | any address |
| `0x2xxx_xxxx` | UART | `[2]` | 8 bytes |
| `0x3xxx_xxxx` | SPI master | `[2]` | 8 bytes |
| `0x8xxx_xxxx` | RAM 32 KB | `[14:2]` | 32 KB |
| others | none | | |

Always use the canonical addresses from the tables below: the aliases will disappear if the decoder becomes stricter.

Unknown segment: `$fatal` in simulation; in hardware the CPU gets `mem_ready`, reads return 0
and writes are dropped. Nobody sees the error.

Every access takes two cycles: `mem_ready` is registered and comes one cycle after `mem_valid`.

## Memory

| Address | Size | What |
|---|---|---|
| `0x0000_0000` | 4 KB | Boot ROM, `fw/boot.hex` via `$readmemh`. The CPU starts here after reset. Writes are ignored. |
| `0x8000_0000` | 30 KB | User program (`fw/app.ld`); the entry point is always here |
| `0x8000_7800` | 1 KB | Bootloader stack, grows down from `0x8000_7C00` |
| `0x8000_7C00` | 1 KB | `BOOTRAM`: bootloader `.data` and `.bss` (`fw/boot.ld`) |

RAM supports byte and halfword writes (`sb`, `sh`) through `mem_wstrb`.
Reset neither clears nor initialises RAM: after S1 it holds whatever was there before.

## Registers

### LEDs, `0x1000_0000`

| Bits | Access | What |
|---|---|---|
| `[5:0]` | R/W | 1 = LED on. The inversion for the active-low LEDs is done in hardware (`leds_n`). |
| `[31:6]` | R | 0 |

A write takes effect only with `mem_wstrb[0]`: `sb` or `sw` to the address itself work,
`sb` to `0x1000_0001` is lost. Reset value 0, all LEDs off.

### UART: data, `0x2000_0000`

115200 8N1, divider 234 (0.16 % error).

| Access | What |
|---|---|
| Write | Send the low byte. **If `TX_BUSY = 1`, the byte is lost**: there is no queue. |
| Read | Last received byte. **Side effect:** clears `RX_VALID`. |

If no byte has arrived, a read returns the old one. Check `RX_VALID` first.

### UART: status, `0x2000_0004`

| Bit | Name | Access | What |
|---|---|---|---|
| 0 | `RX_VALID` | R | A byte has arrived and has not been read. Cleared by reading the data register. |
| 1 | `TX_BUSY` | R | Transmitter busy; data writes are ignored now. |
| 2 | `RX_OVER` | R/W1C | A new byte arrived before the old one was read: the old one is lost. Stays set until 1 is written to this bit. Reading data does not clear it. |
| `[31:3]` | | R | 0 |

Sending: wait for `TX_BUSY = 0`, write the byte.
Receiving: wait for `RX_VALID = 1`, read the byte. Check `RX_OVER` when losing a byte matters.

In a continuous stream a byte arrives every ~87 µs (~2340 cycles): the previous one must be taken within that time.

### SPI master

Byte shifting is in `rtl/spi.sv` (`MODE(0)`); the `CS` register and the bus glue are in `rtl/soc.sv`.

Drives the SPI flash (the same chip that holds the bitstream). Mode 0: `SCK` idles at 0, the slave
latches `MOSI` on the rising edge of `SCK`, the master drives the next bit on the falling edge and
latches `MISO` on the rising edge. MSB first. `SCK` = clk / 2 = 13.5 MHz, 2 `clk` cycles per bit, 16 per byte.

Every write to the data register is an **exchange**: the CPU byte goes out on `MOSI` while the
flash byte is shifted in from `MISO`. To get a byte from the flash, write a dummy byte (`0x00`),
wait for `BUSY = 0` and read.

#### SPI: data, `0x3000_0000`

| Access | What |
|---|---|
| Write | Start an exchange with the low byte (needs `mem_wstrb[0]`). Exactly one exchange per bus transaction. **If `BUSY = 1`, the write is lost.** |
| Read | Byte received by the last exchange. No side effects. |

#### SPI: control and status, `0x3000_0004`

| Bit | Name | Access | What |
|---|---|---|---|
| 0 | `BUSY` | R | Exchange in progress. Writes to this bit are ignored. |
| 1 | `CS` | R/W | 1 = flash selected (`cs_n = 0`). Written with `mem_wstrb[0]`. |
| `[31:2]` | | R | 0 |

After reset: `BUSY = 0`, `CS = 0`, data 0.

Change `CS` only when `BUSY = 0`: the hardware does not guard against a change mid-exchange, the byte would be cut off.
A flash transaction is everything between `CS = 1` and `CS = 0`. Raising `CS` ends it.

#### Sequences

Reading the JEDEC ID (command `0x9F`):

1. `CS = 1`
2. write `0x9F`, wait for `BUSY = 0`; the received byte is garbage, the flash has not got the command yet
3. three times: write `0x00`, wait for `BUSY = 0`, read → manufacturer, memory type, capacity
4. `CS = 0`

Reading data (command `0x03`, 24-bit address):

1. `CS = 1`
2. write `0x03`, `A[23:16]`, `A[15:8]`, `A[7:0]`, waiting for `BUSY = 0` after each; the replies are not needed
3. N times: write `0x00`, wait, read; the flash increments the address itself
4. `CS = 0`

**Read only.** Do not send write or erase commands (`0x02`, `0x20`, `0xD8`, `0xC7`, `0x06`):
the flash holds the bitstream.

#### Pins

| Signal | Pin | Direction | Note |
|---|---|---|---|
| `cs_n` | 60 | output | 1 when idle |
| `sclk` | 59 | output | 0 when idle (mode 0) |
| `mosi` | 61 | output | flash MSPI_DI |
| `miso` | 62 | input | flash MSPI_DO; `PULL_MODE=UP`; no synchroniser needed, the data comes in response to our `SCK` |
| `wp_n` | 57 | output | always 1 |
| `hold_n` | 63 | output | always 1, otherwise the flash may pause |

The MSPI pins are available as GPIO only with `gowin_pack --mspi_as_gpio` (set in the `Makefile`). They go back
to the configuration logic only when a bitstream is loaded again; S1 does not affect them.
Verified on the board (2026-12-14): JEDEC ID `0B 40 17` (8 MB), a `0x03` read at `0x000000`
returns the start of the bitstream (`FF`×22, `A5 C3`).
