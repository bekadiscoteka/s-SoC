#include <peripherals.h>
#include <stddef.h>
#include <stdint.h>

#define UART		(*(volatile uint8_t *)0x20000000)
#define UART_STATUS	(*(volatile uint8_t *)0x20000004)
#define TX_BUSY		(UART_STATUS & 2)
#define RX_VALID	(UART_STATUS & 1)
#define RX_OVER		(UART_STATUS & 4)

#define SPI         (*(volatile uint8_t *)0x30000000)
#define SPI_STATUS  (*(volatile uint8_t *)0x30000004)
#define SPI_BUSY    (SPI_STATUS & 1)
#define SPI_CS      (SPI_STATUS & 2)

void uart_putc(char c)
{
	while (TX_BUSY)
		;
	UART = c;
	while (TX_BUSY)
		;
}

uint8_t uart_getc(void) {

	while (!RX_VALID) 
        ;

	return UART;
}

uint8_t spi_transfer(uint8_t c) {
	while (SPI_BUSY)
	;
	SPI = c;
	while (SPI_BUSY)
	;
	return SPI;
}




