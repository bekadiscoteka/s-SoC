# Bootloader handshake process
All the communication is through UART (115200 8N1) and in little endian type 
CRC32 is zlib.crc32

1. After succesfull boot, CPU prints a banner line, then 'N', waits for the line to be quiet (50ms), and sends "ready" signal: '>' 
   After the first '>' of each start the bootloader waits 1 s for a UART byte; if none comes it boots from the SPI flash (see "Boot from SPI flash" below).
2. Host PC starts with a header:
	2.1: 6 byte magic string: "listen". 
	2.2: 32 bit load address. Only 0x80000000 (RAM origin) is accepted, anything else is 'NO'.
	2.3: 16 bit size of the program in bytes ( not including CRC and the end )
	2.4: 32 bit CRC of the 12 bytes above (magic + addr + size)

3. bootloader responds if stage 2 is successfull:
- YES = 'Y'
- NO  = 'N'

4. Host PC starts sending the program 
At the end it will send CRC32 for the whole program  

5. Program answers if that was successfull. 
- YES = 'Y'
- NO  = 'N'

6. After 'Y', bootloader calls 0x80000000 (the program entry is always the RAM origin, not taken from the header).
If the program returns, bootloader restarts from ROM (0x00000000), from stage 1.

After any 'NO', bootloader is reset to initial stage
during the handshake, if any bytes are delayed from Host side, bootloader at max waits 50ms, after which it will send 'N' and reset
(the wait for magic bytes has no timeout: a wrong magic byte silently restarts magic matching and sends '>' again)
reset means bootloader will wait the line to be quiet (50ms as well), and then sends ready signal '>' again, starting from 1 stage

the program size should satisfy: size < 30720 bytes (30KB), so the program stays below the bootloader's RAM at 0x80007C00

# Boot from SPI flash

Lets the board start a program without a PC. The image is written by the host with
`make flash APP=<name>` (`tools/mkimg.py` builds `fw/<name>.img` from `fw/<name>.bin`).

## When

Only once per start of the bootloader (power-up, S1, or a program returning to ROM):
after the first '>' the bootloader waits 1 s (`BOOT_WAIT_MS`).
- A UART byte arrives: the flash is skipped, the byte is taken as the first magic byte, UART loading goes on as above.
- The line stays quiet: the bootloader reads the flash.

## Image format

Stored at flash offset `0x500000` (the bitstream occupies the start of the flash, ~907 KB).
Little endian, CRC32 is zlib.crc32.

| Offset | Size | Field | Rule |
|---|---|---|---|
| 0x00 | 4 | magic | ASCII "PSOC" |
| 0x04 | 4 | load_addr | must be 0x80000000 (RAM origin) |
| 0x08 | 4 | length | program size in bytes, 1..30719 (same limit as UART) |
| 0x0C | 4 | data_crc | CRC32 of the program bytes |
| 0x10 | 4 | header_crc | CRC32 of header bytes 0x00..0x0F |
| 0x14 | length | data | the program (`.bin`), copied to load_addr |

## Read and checks

The whole image is read in one SPI transaction: command `0x03`, 24-bit address `0x500000`,
then the header and the data back to back. Checks are done in this order, each with its message:

1. First 4 bytes all `0xFF` -> `flash: empty` (erased flash, nothing written).
2. Wrong magic -> `flash: no image` (something else is stored there).
3. header_crc mismatch -> `flash: bad header`.
4. load_addr not 0x80000000, or length outside 1..30719 -> `flash: bad size`.
5. Copy the data to RAM while computing its CRC; mismatch -> `flash: bad crc`
   (e.g. a write interrupted after the header: the tail reads `0xFF`).
6. Otherwise -> `flash: boot`, then jump to 0x80000000, as after a UART load.

Steps 1-4 are done before anything is copied: header_crc only proves the header is intact,
not that its values are sane, and an oversized length would overwrite the bootloader's stack
(0x80007800) and BOOTRAM (0x80007C00) before the data CRC could be checked.
After `flash: bad crc` the program area of RAM holds garbage; it is never executed.

## After an error

The bootloader prints '>' again and waits for UART with no timeout. The flash is not retried
until the next start (S1 or power cycle), so a bad image cannot lock out UART loading.

# There is no CPU instruction cache reset yet, and transformation to VexRV should consider it !
