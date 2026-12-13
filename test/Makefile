# Тесты в симуляции: make (все), make uart, make boot, make spi.
# Запускать из этой папки или из корня: make tests.

PREFIX := riscv64-unknown-elf-
RTL    := $(addprefix ../rtl/, soc.sv picorv32.v uart.sv ram.sv rom.sv spi.sv)

all: uart boot spi

uart: build/uart.vvp
	vvp -n $<

boot: build/boot.vvp
	vvp -n $<

spi: build/spi.vvp
	vvp -n $<

build/uart.vvp: tb_uart.sv ../rtl/uart.sv | build
	iverilog -g2012 -o $@ $^

build/boot.vvp: tb_boot.sv $(RTL) ../fw/boot.hex build/frames.hex | build
	iverilog -g2012 -o $@ -DBOOT_HEX='"../fw/boot.hex"' -DFRAMES='"build/frames.hex"' tb_boot.sv $(RTL)

# SoC + модель флеш, программа fw/spi_flash_test.c через загрузчик.
build/spi.vvp: tb_spi.sv flash_model.sv $(RTL) ../fw/boot.hex build/spi_frames.hex | build
	iverilog -g2012 -o $@ -DBOOT_HEX='"../fw/boot.hex"' -DFRAMES='"build/spi_frames.hex"' tb_spi.sv flash_model.sv $(RTL)

build/spi_frames.hex: ../fw/spi_flash_test.bin ../tools/load.py | build
	python3 ../tools/load.py --emit $@ $<

# Загрузчик собирает fw/Makefile, он же следит за его исходниками.
../fw/boot.hex ../fw/spi_flash_test.bin: FORCE
	$(MAKE) -C ../fw $(@F)

# Тестовая программа -> кадры протокола тем же скриптом, что грузит плату.
build/app.bin: app.S | build
	$(PREFIX)gcc -march=rv32i -mabi=ilp32 -nostdlib -Wl,-Ttext=0x80000000 -o build/app.elf $<
	$(PREFIX)objcopy -O binary -j .text build/app.elf $@

build/frames.hex: build/app.bin ../tools/load.py
	python3 ../tools/load.py --emit $@ $<

build:
	mkdir -p $@

clean:
	rm -rf build *.vcd

FORCE:

.PHONY: all uart boot spi clean FORCE
