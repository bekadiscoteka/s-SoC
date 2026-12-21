# Прошивки:
#   boot.hex  загрузчик, лежит в ROM и попадает в битстрим ($readmemh в rom.sv)
#   <имя>.bin программа <имя>.c + общий crt0.S/wait.S/peripherals.c, грузится в RAM по UART
#             (make load APP=<имя>, по умолчанию main)
#   <имя>.img образ для SPI-флеш: заголовок + <имя>.bin (make flash APP=<имя>)
#   boot_fast.hex загрузчик для симуляции: ждёт UART 2 мс вместо 1 с

PREFIX := riscv64-unknown-elf-
CFLAGS := -march=rv32i -mabi=ilp32 -nostdlib -ffreestanding -O2 -Wall

BOOT_SRC := boot.S boot.c
APP_LD   := app.ld
APP_SRC  := crt0.S wait.S peripherals.c   # общее для всех программ
# Библиотека периферии (include/peripherals.h): неиспользуемые функции выкидывает --gc-sections.
APP_FLAGS := -Iinclude -ffunction-sections -fdata-sections -Wl,--gc-sections

all: boot.hex main.bin

boot.elf: boot.ld $(BOOT_SRC)
	$(PREFIX)gcc $(CFLAGS) -Tboot.ld -o $@ $(BOOT_SRC)

# Любая программа: main.elf из main.c, spi_flash_test.elf из spi_flash_test.c.
# boot.elf собирается своим правилом выше, явное правило важнее шаблона.
%.elf: %.c $(APP_LD) $(APP_SRC) include/peripherals.h
	$(PREFIX)gcc $(CFLAGS) $(APP_FLAGS) -T$(APP_LD) -o $@ $(APP_SRC) $<

boot_fast.elf: boot.ld $(BOOT_SRC)
	$(PREFIX)gcc $(CFLAGS) -DBOOT_WAIT_MS=2 -Tboot.ld -o $@ $(BOOT_SRC)

%.hex: %.elf
	$(PREFIX)objcopy -O verilog --verilog-data-width=4 $< $@

%.bin: %.elf
	$(PREFIX)objcopy -O binary $< $@

%.img: %.bin ../tools/mkimg.py
	python3 ../tools/mkimg.py $< $@

# Листинг для отладки: make boot.lst / make main.lst
%.lst: %.elf
	$(PREFIX)objdump -h -d $< > $@

clean:
	rm -f *.elf *.hex *.bin *.img *.lst

.PHONY: all clean

# .elf промежуточный в цепочке .c -> .elf -> .bin: не удалять, он нужен для листинга.
.SECONDARY:
