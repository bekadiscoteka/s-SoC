
#include <stdint.h>
#include <stddef.h>


#define MS_TO_CYCLE(ms) ( 27000 * (ms) )

/* Тишина на линии перед '>' (doc/bootloader.md, стадия 1) */
#define QUIET_MS		50

/* Сколько ждать каждый байт посреди UART-протокола (doc/bootloader.md) */
#define BYTE_TIMEOUT_MS	50

#define RAM_ORIGIN	( 0x80000000 ) 
#define RAM_SIZE	( 30720 )

#define UART		(*(volatile uint8_t *)0x20000000)
#define UART_STATUS	(*(volatile uint8_t *)0x20000004)
#define TX_BUSY		(UART_STATUS & 2)
#define RX_VALID	(UART_STATUS & 1)
#define RX_OVER		(UART_STATUS & 4)

#define SPI		(*(volatile uint8_t *)0x30000000)
#define SPI_STATUS	(*(volatile uint8_t *)0x30000004)
#define SPI_BUSY	(SPI_STATUS & 1)
#define SPI_CS_FLAG	2

/* Образ во флеш (doc/bootloader.md, раздел "Boot from SPI flash") */
#define FLASH_IMAGE	0x500000
#define FLASH_READ	0x03
#define HEADER_SIZE	20
static const char image_magic[] = "PSOC";

/* Сколько ждать UART перед загрузкой из флеш. Тесты собирают загрузчик с меньшим значением. */
#ifndef BOOT_WAIT_MS
#define BOOT_WAIT_MS	1000
#endif

#define POLINOM		( 0xEDB88320 )

static const char magic[] = "listen";
static uint8_t *addr;
static size_t size;
static uint32_t crc32;
static int timeouts = 0;

static void uart_putc(char c)
{
	while (TX_BUSY)
		;
	UART = c;
	while (TX_BUSY)
		;
}

static void uart_puts(const char *s) {
	while ( *s != '\0')
		uart_putc(*s++);
	
}

static uint8_t uart_getc(int timeout_ms) {
	uint32_t init, now;
	__asm__ volatile ("rdcycle %0" : "=r"(init));
	now = init;	

	while (!RX_VALID) {
		if (timeout_ms) {
			if (now - init >= MS_TO_CYCLE(timeout_ms)) {
				timeouts++;
				return -1;
			}
			__asm__ volatile ("rdcycle %0" : "=r"(now));
		}
	}

	return UART;
}

/*
static uint8_t *uart_gets(uint8_t *s) {
	uint8_t *p = s;
	do {
		*p = uart_getc(0);
	} while ( *p++ != '\0' );

	return s;
}
*/

/* flags */
#define CRCRESET	1
#define CRCGET		2

static uint32_t zlib_crc32(uint8_t b, int mode) {

	static uint32_t crc = 0xFFFFFFFF;

	if (mode == CRCGET) 
		return ~crc;

	if (mode == CRCRESET) {
		crc = 0xFFFFFFFF;
		return 0;
	}

	crc ^= (uint32_t) b;


	for (int i=0; i<8; i++) {
		uint8_t lsb = crc & 1;		
		crc >>= 1;
		if (lsb) 
			crc ^= POLINOM;
	}

	return crc;
}


/*
 * Ждать байт UART не дольше timeout_ms; 1, если байт пришёл.
 * В отличие от uart_getc байт не забирается: его потом читает цикл магии.
 */
static int uart_wait(int timeout_ms) {
	uint32_t init, now;
	__asm__ volatile ("rdcycle %0" : "=r"(init));
	do {
		if (RX_VALID)
			return 1;
		__asm__ volatile ("rdcycle %0" : "=r"(now));
	} while (now - init < MS_TO_CYCLE(timeout_ms));
	return 0;
}

/* Обмен байтом по SPI (doc/mmio.md): ждать BUSY = 0, записать, ждать, прочитать. */
static uint8_t spi_transfer(uint8_t b) {
	while (SPI_BUSY)
		;
	SPI = b;
	while (SPI_BUSY)
		;
	return SPI;
}

static uint32_t get32(const uint8_t *p) {
	return (uint32_t) p[0] | (uint32_t) p[1] << 8 | (uint32_t) p[2] << 16 | (uint32_t) p[3] << 24;
}

/*
 * Загрузка образа из флеш одной транзакцией 0x03: заголовок, потом данные.
 * Всё проверяется до копирования: битая длина не должна затереть BOOTRAM и стек загрузчика.
 * 1 = программа в RAM и CRC сошёлся, 0 = ошибка (сообщение уже напечатано).
 */
static int flash_boot(void) {
	uint8_t h[HEADER_SIZE];
	const char *err = 0;
	uint32_t length = 0;

	SPI_STATUS = SPI_CS_FLAG;
	spi_transfer(FLASH_READ);
	spi_transfer((FLASH_IMAGE >> 16) & 0xFF);
	spi_transfer((FLASH_IMAGE >> 8) & 0xFF);
	spi_transfer(FLASH_IMAGE & 0xFF);

	zlib_crc32(0, CRCRESET);
	for (int i = 0; i < HEADER_SIZE; i++) {
		h[i] = spi_transfer(0x00);
		if (i < HEADER_SIZE - 4)
			zlib_crc32(h[i], 0);
	}

	length = get32(h + 8);

	if (get32(h) == 0xFFFFFFFF)
		err = "flash: empty";
	else if (h[0] != image_magic[0] || h[1] != image_magic[1] || h[2] != image_magic[2] || h[3] != image_magic[3])
		err = "flash: no image";
	else if (zlib_crc32(0, CRCGET) != get32(h + 16))
		err = "flash: bad header";
	else if (get32(h + 4) != RAM_ORIGIN || length == 0 || length >= RAM_SIZE)
		err = "flash: bad size";
	else {
		uint8_t *dst = (uint8_t *) RAM_ORIGIN;
		zlib_crc32(0, CRCRESET);
		for (uint32_t i = 0; i < length; i++) {
			uint8_t b = spi_transfer(0x00);
			dst[i] = b;
			zlib_crc32(b, 0);
		}
		if (zlib_crc32(0, CRCGET) != get32(h + 12))
			err = "flash: bad crc";
	}

	SPI_STATUS = 0;

	uart_puts(err ? err : "flash: boot");
	uart_puts("\n\r");
	return err == 0;
}

int main(void) {
	
	uart_puts("picoSoC boot v0.1\n\r");

	enum { MAGIC, ADDR, SIZE, CRC, RESET, LOAD, JUMP, FINISH } state = RESET;
	uint8_t c;
	int flash_tried = 0;	/* флеш пробуется один раз за старт, после ошибки только UART */
	while (1) {
		
		if (timeouts > 0) {
			timeouts = 0;
			state = RESET;
		}

		switch (state) {

			case RESET:
				addr = 0;
				size = 0;
				crc32 = 0;
				zlib_crc32(0, CRCRESET);
				uart_putc('N');
				/* ждать QUIET_MS тишины: каждый пришедший байт выбрасывается и начинает отсчёт заново */
				while (uart_wait(QUIET_MS))
					(void) UART;
				state = MAGIC;
			break;

			case MAGIC:
				zlib_crc32(0, CRCRESET);
				const char *magicp = magic;
				uart_putc('>');

				if (!flash_tried) {
					flash_tried = 1;
					if (!uart_wait(BOOT_WAIT_MS)) {
						/* при ошибке state остаётся MAGIC: снова '>' и ждать UART без таймаута */
						if (flash_boot())
							state = JUMP;
						break;
					}
				}
				while ( *magicp++ == (c=uart_getc(0)) ) {
					zlib_crc32(c, 0);
					if ( *magicp == '\0' ) {
						state = ADDR;
						break;
					}
				}
			break;
			case ADDR:
				for (int i=0; i < 4; i++) {
					addr += ((uint32_t) (c=uart_getc(BYTE_TIMEOUT_MS))) << i*8;
					zlib_crc32(c, 0);
				}
				
				state = addr == (void*) RAM_ORIGIN ? SIZE : RESET; 
			break;

			case SIZE:
				for (int i=0; i < 2; i++) { 
					size += ( (uint32_t) (c=uart_getc(BYTE_TIMEOUT_MS)) ) << i*8;
					zlib_crc32(c, 0);
				}

				state = size < RAM_SIZE ? CRC : RESET;	
			break;
			case CRC: 
				
				for (int i=0; i < 4; i++) 
					crc32 += ( (uint32_t) uart_getc(BYTE_TIMEOUT_MS) ) << i*8;

				if (crc32 == zlib_crc32(0, CRCGET)) {
					state = LOAD;
					uart_putc('Y');
				} else 
					state = RESET;

			break;

			case LOAD:
				zlib_crc32(0, CRCRESET);	
				for (size_t i=0; i<size; i++) {
					*addr++ = (c=uart_getc(BYTE_TIMEOUT_MS));
					zlib_crc32(c, 0);
					if (timeouts > 0)
						break;
				}

				if (timeouts > 0)
					break;
				
				crc32 = 0;
				for (int i=0; i<4; i++)
					crc32 += ( (uint32_t) uart_getc(BYTE_TIMEOUT_MS) ) << i*8;
					
				if (zlib_crc32(0, CRCGET) == crc32) {
					uart_putc('Y');
					state = JUMP;
				}
				else 
					state = RESET;
			break;	
			case JUMP:
				__asm__(
					"call ram_origin\n"
					"j rom_origin"
				);
				
			break;

			default: __asm__ ("ebreak");break;
		}
	}

	
}
