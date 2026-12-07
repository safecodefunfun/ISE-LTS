module top(
    input  wire clk,
    input  wire btn,
    output reg  led
);
    reg [23:0] counter = 0;
    always @(posedge clk) begin
        counter <= counter + 1;
        if (btn)
            led <= counter[23];
        else
            led <= 1'b0;
    end
endmodule