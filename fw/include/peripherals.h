/*
 * Периферия picoSoC для программ: регистры (doc/mmio.md) и функции (peripherals.c).
 *
 *   #include <peripherals.h>      сборка: -Iinclude, peripherals.c линкуется в каждую программу
 *
 * Регистры можно трогать и напрямую: LEDS = 0x3F; if (UART_STATUS & UART_RX_VALID) ...
 * Умножения на переменную в функциях нет: libgcc не линкуется (__mulsi3).
 */
#ifndef PERIPHERALS_H
#define PERIPHERALS_H

#include <stddef.h>
#include <stdint.h>

#define CLK_HZ		27000000u
#define CYCLES_PER_MS	(CLK_HZ / 1000)

/* Светодиоды: биты [5:0], 1 = горит (инверсия в железе) */
#define LEDS		(*(volatile uint8_t *)0x10000000)

/* UART 115200 8N1 */
#define UART_DATA	(*(volatile uint8_t *)0x20000000)	/* запись = отправить, чтение = забрать принятый */
#define UART_STATUS	(*(volatile uint8_t *)0x20000004)
#define UART_RX_VALID	0x01	/* пришёл байт */
#define UART_TX_BUSY	0x02	/* идёт отправка */
#define UART_RX_OVER	0x04	/* переполнение приёма, сброс записью 1 */

/* SPI-мастер (флеш): mode 0, MSB first */
#define SPI_DATA	(*(volatile uint8_t *)0x30000000)	/* запись = обмен байтом, чтение = последний принятый */
#define SPI_STATUS	(*(volatile uint8_t *)0x30000004)
#define SPI_BUSY	0x01	/* R: идёт обмен */
#define SPI_CS		0x02	/* R/W: 1 = флеш выбрана (cs_n = 0) */

/* Команды SPI-флеш, которые можно слать с CPU: только чтение.
 * Запись и стирание запрещены, в той же флеш лежит битстрим. */
#define FLASH_CMD_READ		0x03	/* + 24-битный адрес, дальше данные подряд */
#define FLASH_CMD_READ_STATUS	0x05
#define FLASH_CMD_READ_ID	0x9F	/* JEDEC ID, на плате 0B 40 17 */

/* Время: счётчик тактов CPU (rdcycle), переполняется через ~159 с */
uint32_t cycles(void);
void delay_ms(uint32_t ms);

/* UART */
void uart_putc(char c);
void uart_puts(const char *s);
void uart_puthex8(uint8_t v);		/* "3F" */
void uart_puthex32(uint32_t v);		/* "80000000" */
int  uart_rx_ready(void);		/* 1, если есть принятый байт */
uint8_t uart_getc(void);		/* ждёт байт без ограничения */
int  uart_getc_timeout(uint32_t ms);	/* байт 0..255 или -1, если за ms ничего не пришло */

/* SPI: одна команда флеш = один интервал CS */
void spi_select(void);
void spi_deselect(void);
uint8_t spi_transfer(uint8_t b);

/* SPI-флеш */
void flash_read_id(uint8_t id[3]);
uint8_t flash_read_status(void);
void flash_read(uint32_t addr, void *buf, size_t n);

#endif /* PERIPHERALS_H */
