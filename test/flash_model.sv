`timescale 1ns/1ps

// Поведенческая модель SPI NOR флеш (mode 0, старший бит первым) для симуляции.
// Только то, что нужно этапу 2.3, и проверки протокола, которые на плате видны не сразу.
//
//   0x9F  JEDEC ID: ID0, ID1, ID2, дальше 00
//   0x05  регистр статуса: STATUS, повторяется
//   0x03  чтение: 3 байта адреса (старший первым), дальше byte_at(адрес++)
//
// Содержимое: ниже 0x500000 младший байт адреса (00 01 02 ...); с 0x500000 образ из файла
// +IMAGE=<hex, байт на строку> (tools/mkimg.py --hex), без него и дальше образа FF (пусто).
//   0xAB  выход из power-down: ответа нет
//
// Как настоящая флеш: команда — только первый байт после спада cs_n; в фазе ответа
// MOSI не слушается, следующую команду можно дать только после подъёма cs_n.
// Тест падает на: командах записи и стирания, неизвестной команде,
// cs_n посреди байта, sclk = 1 на спаде cs_n (не mode 0), и на байте MOSI в фазе ответа,
// отличном от фиктивных 00/FF. Настоящая флеш такой байт молча пропустит, а для программы
// это почти всегда новая команда, отправленная без подъёма cs_n.

module flash_model #(
	parameter logic [7:0] ID0 = 8'h0B,   // как на плате (2026-12-14): XTX
	parameter logic [7:0] ID1 = 8'h40,
	parameter logic [7:0] ID2 = 8'h17,   // 2^23 = 8 МБ
	parameter logic [7:0] STATUS = 8'h00,
	parameter realtime    T_OUT = 7ns    // от спада sclk до нового бита на miso
) (
	input  logic cs_n, sclk, mosi,
	output logic miso
);

	localparam int IMG_BASE = 24'h500000;
	localparam int IMG_SIZE = 32768;
	logic [7:0] img [0:IMG_SIZE-1];

	initial begin
		string f;
		for (int i = 0; i < IMG_SIZE; i++)
			img[i] = 8'hFF;
		if ($value$plusargs("IMAGE=%s", f)) begin
			$display("flash: образ %s по %06h", f, IMG_BASE);
			$readmemh(f, img);
		end
	end

	function automatic logic [7:0] byte_at(input logic [23:0] a);
		if (a < IMG_BASE)
			return a[7:0];
		else if (a < IMG_BASE + IMG_SIZE)
			return img[a - IMG_BASE];
		else
			return 8'hFF;
	endfunction

	typedef enum { CMD, ID, STAT, ADDR, DATA, SILENT } state_t;

	state_t      state;
	logic [7:0]  in_byte;    // принимаемый байт
	int          nbits;      // битов с начала транзакции
	logic [7:0]  next_out;   // что выдать в следующем байте
	logic [7:0]  out_byte;   // что выдаётся сейчас
	int          id_idx;
	int          addr_bytes;
	logic [23:0] addr;

	logic miso_r = 1'b1;
	assign miso = cs_n ? 1'b1 : miso_r;   // при поднятом cs_n выход флеш отпущен, на линии подтяжка

	always @(negedge cs_n) begin
		if (sclk !== 1'b0)
			$fatal(1, "flash: cs_n опущен при sclk = %b, ожидается mode 0 (sclk = 0)", sclk);
		state    = CMD;
		nbits    = 0;
		next_out = 8'hFF;
		out_byte = 8'hFF;
	end

	always @(posedge cs_n)
		if (nbits % 8 != 0)
			$fatal(1, "flash: cs_n поднят посреди байта (бит %0d)", nbits % 8);

	// Приём: по фронту sclk.
	always @(posedge sclk) if (!cs_n) begin
		in_byte = {in_byte[6:0], mosi};
		nbits++;
		if (nbits % 8 == 0)
			byte_done(in_byte);
	end

	// Выдача: по спаду sclk. Спад после 8-го фронта открывает следующий байт.
	always @(negedge sclk) if (!cs_n) begin
		if (nbits % 8 == 0)
			out_byte = next_out;
		miso_r  <= #(T_OUT) out_byte[7];
		out_byte = {out_byte[6:0], 1'b1};
	end

	task automatic byte_done(input logic [7:0] b);
		if ((state == ID || state == STAT || state == DATA) && b != 8'h00 && b != 8'hFF)
			$fatal(1, "flash: в фазе ответа на MOSI пришёл %02h, а не фиктивный 00/FF: команда без подъёма cs_n?", b);
		case (state)
			CMD: begin
				$display("flash: команда %02h", b);
				case (b)
					8'h9F: begin state = ID; next_out = ID0; id_idx = 1; end
					8'h05: begin state = STAT; next_out = STATUS; end
					8'h03: begin state = ADDR; addr_bytes = 0; addr = '0; end
					8'hAB: state = SILENT;
					8'h06, 8'h02, 8'h20, 8'h52, 8'hD8, 8'h60, 8'hC7, 8'h01:
						$fatal(1, "flash: команда записи или стирания %02h запрещена (во флеш битстрим)", b);
					default:
						$fatal(1, "flash: неизвестная команда %02h", b);
				endcase
			end
			ID: begin
				case (id_idx)
					1: next_out = ID1;
					2: next_out = ID2;
					default: next_out = 8'h00;
				endcase
				id_idx++;
			end
			STAT: next_out = STATUS;
			ADDR: begin
				addr = {addr[15:0], b};
				addr_bytes++;
				if (addr_bytes == 3) begin
					$display("flash: чтение с адреса %06h", addr);
					next_out = byte_at(addr);
					addr++;
					state = DATA;
				end
			end
			DATA: begin
				next_out = byte_at(addr);
				addr++;
			end
			SILENT: ;
		endcase
	endtask

endmodule
