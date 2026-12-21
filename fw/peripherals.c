/* Функции периферии picoSoC, описание в include/peripherals.h. */
#include <peripherals.h>

/* ---------- время ---------- */

uint32_t cycles(void) {
	uint32_t c;
	__asm__ volatile ("rdcycle %0" : "=r"(c));
	return c;
}

/* По миллисекунде за проход: ms * CYCLES_PER_MS потребовал бы __mulsi3. */
void delay_ms(uint32_t ms) {
	while (ms--) {
		uint32_t start = cycles();
		while (cycles() - start < CYCLES_PER_MS)
			;
	}
}

/* ---------- UART ---------- */

/* Ждать только перед записью: после неё CPU свободен, пока байт уходит. */
void uart_putc(char c) {
	while (UART_STATUS & UART_TX_BUSY)
		;
	UART_DATA = c;
}

void uart_puts(const char *s) {
	while (*s)
		uart_putc(*s++);
}

static const char hex_digits[] = "0123456789ABCDEF";

void uart_puthex8(uint8_t v) {
	uart_putc(hex_digits[v >> 4]);
	uart_putc(hex_digits[v & 0xF]);
}

void uart_puthex32(uint32_t v) {
	for (int shift = 24; shift >= 0; shift -= 8)
		uart_puthex8(v >> shift);
}

int uart_rx_ready(void) {
	return (UART_STATUS & UART_RX_VALID) != 0;
}

uint8_t uart_getc(void) {
	while (!uart_rx_ready())
		;
	return UART_DATA;
}

/* int, а не uint8_t: иначе -1 (таймаут) не отличить от принятого 0xFF. */
int uart_getc_timeout(uint32_t ms) {
	while (ms--) {
		uint32_t start = cycles();
		while (cycles() - start < CYCLES_PER_MS)
			if (uart_rx_ready())
				return UART_DATA;
	}
	return -1;
}

/* ---------- SPI ---------- */

/* CS меняется только между байтами: при BUSY флеш увидела бы обрыв посреди байта. */
void spi_select(void) {
	while (SPI_STATUS & SPI_BUSY)
		;
	SPI_STATUS = SPI_CS;
}

void spi_deselect(void) {
	while (SPI_STATUS & SPI_BUSY)
		;
	SPI_STATUS = 0;
}

/* Запись при BUSY теряется (очереди нет), поэтому ждать до и после. */
uint8_t spi_transfer(uint8_t b) {
	while (SPI_STATUS & SPI_BUSY)
		;
	SPI_DATA = b;
	while (SPI_STATUS & SPI_BUSY)
		;
	return SPI_DATA;
}

/* ---------- SPI-флеш ---------- */

void flash_read_id(uint8_t id[3]) {
	spi_select();
	spi_transfer(FLASH_CMD_READ_ID);
	for (int i = 0; i < 3; i++)
		id[i] = spi_transfer(0x00);
	spi_deselect();
}

uint8_t flash_read_status(void) {
	spi_select();
	spi_transfer(FLASH_CMD_READ_STATUS);
	uint8_t s = spi_transfer(0x00);
	spi_deselect();
	return s;
}

/* Одна команда 0x03 на весь блок: флеш сама наращивает адрес. */
void flash_read(uint32_t addr, void *buf, size_t n) {
	uint8_t *p = buf;
	spi_select();
	spi_transfer(FLASH_CMD_READ);
	spi_transfer(addr >> 16);
	spi_transfer(addr >> 8);
	spi_transfer(addr);
	while (n--)
		*p++ = spi_transfer(0x00);
	spi_deselect();
}
