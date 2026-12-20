`timescale 1ns/1ps

// Загрузка из SPI-флеш: SoC с fw/boot_fast.hex (ждёт UART 2 мс вместо 1 с) и модель флеш,
// в которой по 0x500000 лежит образ из tools/mkimg.py (+IMAGE=<hex>). Сценарий +CASE=:
//
//   ok       целый образ                  -> "flash: boot", программа печатает "OK!"
//   empty    флеш пустая (без +IMAGE)     -> "flash: empty", '>', загрузка по UART работает
//   magic    чужая магия                  -> "flash: no image", '>'
//   header   испорчена длина, CRC старый  -> "flash: bad header", '>'
//   size     длина 64 КБ, заголовок цел   -> "flash: bad size", '>', RAM не тронута
//   data     испорчен байт данных         -> "flash: bad crc", '>'
//
// Запуск: make -C test flash (все случаи). Один: vvp -n build/flash.vvp +CASE=ok +IMAGE=build/img_ok.hex

module tb_flash;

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

	string tcase, msg;

	// Слово RAM сразу за 30 КБ программы: при длине 64 КБ копирование затёрло бы его.
	// Метка кладётся до старта: verilator без X, неинициализированная RAM у него 0.
	localparam int          GUARD      = 30720 / 4;
	localparam logic [31:0] GUARD_MARK = 32'hA5A5_5A5A;

	initial begin
		if ($test$plusargs("vcd")) begin
			$dumpfile("flash.vcd");
			$dumpvars(0, tb_flash);
		end
		soc.ram_inst.mem[GUARD] = GUARD_MARK;

		if (!$value$plusargs("CASE=%s", tcase))
			fail("не задан +CASE");

		// if, а не case: case по string роняет iverilog
		if      (tcase == "ok")     msg = "flash: boot";
		else if (tcase == "empty")  msg = "flash: empty";
		else if (tcase == "magic")  msg = "flash: no image";
		else if (tcase == "header") msg = "flash: bad header";
		else if (tcase == "size")   msg = "flash: bad size";
		else if (tcase == "data")   msg = "flash: bad crc";
		else    fail($sformatf("неизвестный CASE %s", tcase));

		expect_line("flash:", msg);

		if (tcase == "ok") begin
			expect_line("OK!", "OK!");
		end else begin
			phase = "приглашение после ошибки";
			wait_for(">");
			if (tcase == "size" && soc.ram_inst.mem[GUARD] !== GUARD_MARK)
				fail("RAM за 30 КБ изменилась: копирование началось до проверки длины");
			if (tcase == "empty") begin
				phase = "загрузка по UART после ошибки флеш";
				send_frames(0, 16);
				expect_reply("Y");
				send_frames(16, frames.size() - 16);
				expect_reply("Y");
				expect_line("OK!", "OK!");
			end
		end

		phase = "итог";
		if (cs_n !== 1'b1)
			fail("флеш осталась выбрана (cs_n = 0)");

		$display("\nPASS %s", tcase);
		$finish;
	end

endmodule
