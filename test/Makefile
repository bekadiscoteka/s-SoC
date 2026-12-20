# Тесты в симуляции: make (все), make uart, make boot, make spi, make flash.
# Запускать из этой папки или из корня: make tests.
#
# Симулятор: verilator (по умолчанию, в десятки раз быстрее) или iverilog:
#   make SIM=iverilog
# Тестбенчи пишутся так, чтобы шли на обоих: verilator без X (неинициализированное = 0),
# iverilog 12 не умеет return в task и case по string.

SIM    ?= verilator
PREFIX := riscv64-unknown-elf-
RTL    := $(addprefix ../rtl/, soc.sv picorv32.v uart.sv ram.sv rom.sv spi.sv)

# Предупреждения picorv32.v и стиля не нужны, ошибки остаются ошибками.
VFLAGS := --binary --timing -j 0 -Wno-fatal -Wno-lint -Wno-style

# ---------------- тесты: верхний модуль, исходники, define, зависимости ----------------

uart_TOP := uart_tb
uart_SRC := tb_uart.sv ../rtl/uart.sv

# Загрузка по UART: ошибки протокола, тишина перед '>', загрузка test/app.S.
boot_TOP := tb_boot
boot_SRC := tb_boot.sv $(RTL)
boot_DEF := -DBOOT_HEX='"../fw/boot.hex"' -DFRAMES='"build/frames.hex"'
boot_DEP := ../fw/boot.hex build/frames.hex

# SoC + модель флеш, программа fw/spi_flash_test.c через загрузчик.
spi_TOP := tb_spi
spi_SRC := tb_spi.sv flash_model.sv $(RTL)
spi_DEF := -DBOOT_HEX='"../fw/boot.hex"' -DFRAMES='"build/spi_frames.hex"'
spi_DEP := ../fw/boot.hex build/spi_frames.hex

# Загрузка из флеш: загрузчик с коротким ожиданием UART, образы test/app.S (целый и испорченные).
flash_TOP := tb_flash
flash_SRC := tb_flash.sv flash_model.sv $(RTL)
flash_DEF := -DBOOT_HEX='"../fw/boot_fast.hex"' -DFRAMES='"build/frames.hex"'
flash_DEP := ../fw/boot_fast.hex build/frames.hex
FLASH_CASES := ok magic header size data

# ---------------- сборка и запуск под выбранный симулятор ----------------

ifeq ($(SIM),verilator)
sim_exe = build/vl/$(1)/sim
sim_run = $(call sim_exe,$(1))
else ifeq ($(SIM),iverilog)
sim_exe = build/$(1).vvp
sim_run = vvp -n $(call sim_exe,$(1))
else
$(error SIM должен быть verilator или iverilog, а не $(SIM))
endif

all: uart boot spi flash

# Список зависимостей раскрывается второй раз: в нём имя теста ($*, %).
.SECONDEXPANSION:

uart boot spi: %: $$(call sim_exe,%)
	$(call sim_run,$*)

flash: $(call sim_exe,flash) $(FLASH_CASES:%=build/img_%.hex)
	$(call sim_run,flash) +CASE=empty
	$(foreach c,$(FLASH_CASES),$(call sim_run,flash) +CASE=$(c) +IMAGE=build/img_$(c).hex &&) true

build/vl/%/sim: $$($$*_SRC) $$($$*_DEP) | build
	@mkdir -p build/vl/$*
	verilator $(VFLAGS) --top-module $($*_TOP) $($*_DEF) --Mdir build/vl/$* -o sim $($*_SRC)

build/%.vvp: $$($$*_SRC) $$($$*_DEP) | build
	iverilog -g2012 -o $@ $($*_DEF) $($*_SRC)

# ---------------- входные данные ----------------

build/spi_frames.hex: ../fw/spi_flash_test.bin ../tools/load.py | build
	python3 ../tools/load.py --emit $@ $<

build/img_ok.hex: build/app.bin ../tools/mkimg.py | build
	python3 ../tools/mkimg.py --hex $< $@

build/img_%.hex: build/app.bin ../tools/mkimg.py | build
	python3 ../tools/mkimg.py --hex --corrupt $* $< $@

# Загрузчик собирает fw/Makefile, он же следит за его исходниками.
../fw/boot.hex ../fw/boot_fast.hex ../fw/spi_flash_test.bin: FORCE
	$(MAKE) -C ../fw $(@F)

# Тестовая программа -> кадры протокола тем же скриптом, что грузит плату.
build/app.bin: app.S | build
	$(PREFIX)gcc -march=rv32i -mabi=ilp32 -nostdlib -Wl,-Ttext=0x80000000 -o build/app.elf $<
	$(PREFIX)objcopy -O binary -j .text build/app.elf $@

build/frames.hex: build/app.bin ../tools/load.py | build
	python3 ../tools/load.py --emit $@ $<

build:
	mkdir -p $@

clean:
	rm -rf build *.vcd

FORCE:

.PHONY: all uart boot spi flash clean FORCE
