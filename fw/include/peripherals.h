#ifndef PERIPHERALS_H
#define PERIPHERALS_H

#include <stdint.h>

#define CYCLE_50MS	( 27000000 * 0.05 )

/* flash commands */
#define CMD_READ_ID     0x9F
#define CMD_READ_STATUS 0x05
#define CMD_READ_DATA   0x03

#define SPI_CS_FLAG 2

static void uart_putc(char);
static void uart_puts(const char);


static uint8_t uart_getc(void);

static uint8_t spi_transfer(uint8_t);


#endif /* PERIPHERALS_H */