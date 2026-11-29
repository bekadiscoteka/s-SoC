# Bootloader handshake process
All the communication is through UART (115200 8N1) and in little endian type 
CRC32 is zlib.crc32

1. After succesfull boot, CPU prints a banner line, then 'N', waits for the line to be quiet (50ms), and sends "ready" signal: '>' 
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
# There is no CPU instruction cache reset yet, and transformation to VexRV should consider it !
