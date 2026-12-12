/*
SPI module
Author: Yerman B.
*/

module spi #(
    parameter [1:0] MODE = 0
) (
    input  logic         clk, rst_n,

    output logic        mosi, sclk, 
    input  logic        miso, 

    input  logic [7:0]   tx_data,
    input  logic         tx_valid,
    output logic [7:0]  rx_data,
    output logic        ready
);
    localparam IDLE = MODE[1];
    localparam PHA = MODE[0];

    enum logic [1:0] {
        READY,
        SHIFT,
        SAMPLE,
        POL_ADJUST
    } state;

    logic [7:0] tx_reg;
    logic [2:0] bit_select;

    always_ff @(posedge clk) begin
        if (!rst_n) begin
            sclk <= IDLE;
            tx_reg <= 0;
            bit_select <= 7;
            ready <= 1;
            mosi <= 0;
            state <= READY;
        end 

        else case (state)

            READY:
                if (tx_valid) begin
                    tx_reg <= tx_data;
                    state <= SHIFT;
                    ready <= 0;
                    bit_select <= 7;
                end

            SHIFT: begin
                if ( sclk == (IDLE ^ PHA) ) 
                    ;
                else 
                    sclk <= ~sclk;
                mosi <= tx_reg[bit_select];
                state <= SAMPLE;
            end

            SAMPLE: begin
                rx_data[bit_select] <= miso;

                bit_select <= bit_select - 1;
                sclk <= ~sclk;
                if (bit_select == 0) begin
                    state <= POL_ADJUST;
                end else
                    state <= SHIFT;
            end

            POL_ADJUST: begin
                sclk <= IDLE;
                state <= READY;
                ready <= 1;
            end

        endcase
    end

endmodule