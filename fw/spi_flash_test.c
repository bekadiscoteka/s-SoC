
#include <stdint.h>
#include <stddef.h>

#define UART		(*(volatile uint8_t *)0x20000000)
#define UART_STATUS	(*(volatile uint8_t *)0x20000004)
#define TX_BUSY		(UART_STATUS & 2)
#define RX_VALID	(UART_STATUS & 1)
#define RX_OVER		(UART_STATUS & 4)

#define SPI         (*(volatile uint8_t *)0x30000000)
#define SPI_STATUS  (*(volatile uint8_t *)0x30000004)
#define SPI_BUSY    (SPI_STATUS & 1)
#define SPI_CS      (SPI_STATUS & 2)

/* flash commands */
#define CMD_READ_ID 0x9F
#define CMD_READ_STATUS 0x05
#define CMD_READ_DATA 0x03


#define SPI_CS_FLAG 2

static const char hex[] = "0123456789ABCDEF";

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

static uint8_t spi_transfer(uint8_t c) {
    while (SPI_BUSY)
        ;
    SPI = c;
    while (SPI_BUSY)
        ;
    return SPI;
}



int main(void) {
    uart_puts("SPI flash test\n\r");
    uart_puts("SPI controller status:\n\r\tCS\tBUSY\n\r"); 
    uart_putc('\t'); uart_putc(SPI_CS ? '1' : '0'); uart_putc('\t'); uart_putc(SPI_BUSY ? '1' : '0'); uart_puts("\n\r");

    /* get SPI flash ID */
    SPI_STATUS |= SPI_CS_FLAG; 

    uint8_t id[3];
    spi_transfer((uint8_t)CMD_READ_ID); 
    id[0] = spi_transfer(0x00);
    id[1] = spi_transfer(0x00);
    id[2] = spi_transfer(0x00);

    uart_puts("SPI flash ID: ");
    
    uart_putc(hex[id[0] >> 4]);
    uart_putc(hex[id[0] & 0x0F]);
    uart_putc(hex[id[1] >> 4]);
    uart_putc(hex[id[1] & 0x0F]);
    uart_putc(hex[id[2] >> 4]);
    uart_putc(hex[id[2] & 0x0F]);
    uart_puts("\n\r");

    SPI_STATUS &= ~SPI_CS_FLAG;

    /* get SPI flash status register */

    SPI_STATUS |= SPI_CS_FLAG;
    uart_puts("SPI flash status register: ");
    spi_transfer((uint8_t)CMD_READ_STATUS);
    uint8_t status = spi_transfer(0x00);
    uart_putc(hex[status >> 4]);
    uart_putc(hex[status & 0x0F]);
    uart_puts("\n\r");

    SPI_STATUS &= ~SPI_CS_FLAG;

    /* read data from SPI flash */

    SPI_STATUS |= SPI_CS_FLAG;

    uart_puts("SPI flash read data 0x00000000 (first 32 bytes): ");
    spi_transfer((uint8_t)CMD_READ_DATA);
    spi_transfer(0x00); // address byte 1
    spi_transfer(0x00); // address byte 2
    spi_transfer(0x00); // address byte 3
    for (int i = 0; i < 32; i++) {
        uint8_t data = spi_transfer(0x00);
        uart_putc(hex[data >> 4]);
        uart_putc(hex[data & 0x0F]);
        uart_putc(' ');
    }
    uart_puts("\n\r");

    SPI_STATUS &= ~SPI_CS_FLAG; 

    /* read data from SPI flash at address 0x500000 */

    SPI_STATUS |= SPI_CS_FLAG;
    uart_puts("SPI flash read data 0x500000 (first 32 bytes): ");
   
    spi_transfer((uint8_t)CMD_READ_DATA);
    spi_transfer(0x50); // address byte 1
    spi_transfer(0x00); // address byte 2
    spi_transfer(0x00); // address byte 3
    for (int i = 0; i < 32; i++) {
        uint8_t data = spi_transfer(0x00);
        uart_putc(hex[data >> 4]);
        uart_putc(hex[data & 0x0F]);
        uart_putc(' ');
    }
    uart_puts("\n\r");
    SPI_STATUS &= ~SPI_CS_FLAG;

    uart_puts("SPI flash test completed.\n\r");

    while(1)
    ;
    
    return 0;
}


