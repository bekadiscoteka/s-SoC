`timescale 1ns/1ps

// SoC + модель SPI-флеш: загрузчик принимает fw/spi_flash_test.c по UART, программа
// читает флеш и печатает результат. Тест ищет в выводе ожидаемые куски по порядку,
// так что текст вокруг них автор может менять свободно.
//
//   JEDEC ID           0B4017                       (flash_model: ID0..ID2)
//   регистр статуса    00
//   чтение 0x000000    00 01 02 ... 0F              (byte_at: младший байт адреса)
//   чтение 0x500000    FF x16                        (byte_at: пусто)
//
// Протокол SPI проверяет сама модель (cs_n посреди байта, запрещённые команды, mode 0).
// Запуск: make -C test spi. Волны: vvp -n build/spi.vvp +vcd

module tb_spi;

	localparam real CLK_NS = 1.0e9 / 27_000_000;
	localparam real BIT_NS = 1.0e9 / 115_200;

	logic       clk = 0, reset = 0, uart_rx = 1;
	logic       uart_tx;
	logic [5:0] leds_n;
	logic       mosi, sclk, cs_n, wp_n, hold_n, miso;

	picosoc #(.BAUD(115_200), .BOOTFILE(`BOOT_HEX)) soc (.*);
	flash_model flash (.cs_n(cs_n), .sclk(sclk), .mosi(mosi), .miso(miso));

	always #(CLK_NS / 2) clk = ~clk;

	string phase = "старт";

	task automatic fail(input string msg);
		$fatal(1, "FAIL [%s]: %s", phase, msg);
	endtask

	initial begin
		#400ms;
		fail("таймаут");
	end

	// wp_n и hold_n в 0 запрещают запись и ставят флеш на паузу: оба должны быть 1.
	always @(posedge clk)
		if (soc.resetn && (wp_n !== 1'b1 || hold_n !== 1'b1))
			fail($sformatf("wp_n = %b, hold_n = %b, ожидается 1", wp_n, hold_n));

	// ---------------- кадры от load.py ----------------

	logic [7:0] frames [$];

	initial begin
		int fd, b;
		fd = $fopen(`FRAMES, "r");
		if (fd == 0) fail("нет файла кадров");
		while ($fscanf(fd, "%h", b) == 1)
			frames.push_back(8'(b));   // ширина как у очереди: иначе vvp 14 падает
		$fclose(fd);
	end

	// ---------------- линия ПК -> плата ----------------

	task automatic send_byte(input logic [7:0] b);
		uart_rx = 0;
		#(BIT_NS);
		for (int i = 0; i < 8; i++) begin
			uart_rx = b[i];
			#(BIT_NS);
		end
		uart_rx = 1;
		#(BIT_NS);
	endtask

	task automatic send_frames(input int from, input int n);
		logic [7:0] b;
		for (int i = from; i < from + n; i++) begin
			b = frames[i];   // через переменную: иначе vvp 14 падает на элементе очереди
			send_byte(b);
		end
	endtask

	// ---------------- линия плата -> ПК ----------------

	logic [7:0] rx_q [$];

	initial forever begin : tx_monitor
		logic [7:0] b;
		@(negedge uart_tx);
		#(BIT_NS / 2);
		for (int i = 0; i < 8; i++) begin
			#(BIT_NS);
			b[i] = uart_tx;
		end
		#(BIT_NS);
		if (uart_tx !== 1'b1)
			fail("нет стоп-бита");
		$write("%c", b);
		rx_q.push_back(b);
	end

	task automatic next_byte(output logic [7:0] b);
		while (rx_q.size() == 0) @(posedge clk);   // wait() на .size() в iverilog не просыпается
		b = rx_q.pop_front();
	endtask

	task automatic wait_for(input logic [7:0] want);
		logic [7:0] b;
		do next_byte(b); while (b != want);
	endtask

	task automatic expect_reply(input logic [7:0] want);
		logic [7:0] b;
		do next_byte(b); while (b != "Y" && b != "N");
		if (b != want)
			fail($sformatf("ждали '%c', пришло '%c'", want, b));
	endtask

	// Следующая непустая строка вывода, без CR и LF.
	// Без return: iverilog 12 не умеет return из task.
	task automatic get_line(output string line);
		logic [7:0] b;
		bit done = 0;
		line = "";
		while (!done) begin
			next_byte(b);
			if (b == 8'h0A || b == 8'h0D)   // "\r" в литерале iverilog читает как 'r'
				done = (line.len() > 0);
			else
				line = {line, string'(b)};
		end
	endtask

	function automatic bit contains(input string hay, input string needle);
		for (int i = 0; i + needle.len() <= hay.len(); i++)
			if (hay.substr(i, i + needle.len() - 1) == needle)
				return 1;
		return 0;
	endfunction

	// Пропустить строки до той, где есть label; в ней же должна быть want.
	task automatic expect_line(input string label, input string want);
		string line;
		phase = label;
		do get_line(line); while (!contains(line, label));
		if (!contains(line, want))
			fail($sformatf("в строке \"%s\" нет \"%s\"", line, want));
	endtask

	// ---------------- сценарий ----------------

	string data_lo, data_hi;

	initial begin
		if ($test$plusargs("vcd")) begin
			$dumpfile("spi.vcd");
			$dumpvars(0, tb_spi);
		end

		// Вручную: %02X в этом iverilog даёт 00000000 (ширина и регистр игнорируются).
		for (int i = 0; i < 16; i++) begin
			logic [7:0] d;
			d = (i < 10) ? 8'("0" + i) : 8'("A" + i - 10);
			data_lo = {data_lo, "0", string'(d), " "};
			data_hi = {data_hi, "FF "};
		end

		phase = "приглашение";
		wait_for(">");

		phase = "загрузка программы";
		send_frames(0, 16);
		expect_reply("Y");
		send_frames(16, frames.size() - 16);
		expect_reply("Y");

		expect_line("ID:",        "0B4017");
		expect_line("register:",  "00");
		expect_line("0x00000000", data_lo.substr(0, data_lo.len() - 2));
		expect_line("0x500000",   data_hi.substr(0, data_hi.len() - 2));
		expect_line("completed",  "completed");

		phase = "итог";
		if (cs_n !== 1'b1)
			fail("после программы флеш осталась выбрана (cs_n = 0)");

		$display("\nPASS");
		$finish;
	end

endmodule
