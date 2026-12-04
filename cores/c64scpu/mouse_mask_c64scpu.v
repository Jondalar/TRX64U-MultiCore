// mouse_mask for the C64SCPU core: a copy of the module in cores/c128/pot_port.v (T269 D10). The C64SCPU reads the POT modules
// of cores/c64u/pot_port.v (no port-2 generator input), so it takes only this module from the C128's file.
// The USB mouse's port: every joystick source of that port is masked and driven by the mouse's buttons.

module mouse_mask (
    input  wire       clk,
    input  wire [3:0] mode,         // POT_MODE, other clock
    input  wire [9:0] joy_a,        // port 1 as the keyboard reads it
    input  wire [9:0] joy_b,        // port 2
    input  wire [1:0] emu,          // flags[10:9]: the keyboard's joystick emulation, b0 port 1, b1 port 2
    output wire [9:0] joy_a_k,
    output wire [9:0] joy_b_k,
    output wire [1:0] emu_k
);
    (* ASYNC_REG = "TRUE" *) reg [3:0] m_s1 = 4'd0;
    (* ASYNC_REG = "TRUE" *) reg [3:0] m_s2 = 4'd0;
    always @(posedge clk) begin
        m_s1 <= mode;
        m_s2 <= m_s1;
    end
    wire       p1  = m_s2[0] && !m_s2[1];
    wire       p2  = m_s2[0] &&  m_s2[1];
    wire [9:0] btn = {5'b0, m_s2[2], 3'b000, m_s2[3]};
    assign joy_a_k = (p1 ? (joy_a & 10'h380) | btn : joy_a);
    assign joy_b_k = (p2 ? (joy_b & 10'h380) | btn : joy_b);
    assign emu_k   = {emu[1] && !p2, emu[0] && !p1};
endmodule
