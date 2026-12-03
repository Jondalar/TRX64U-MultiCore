// ColecoVision: the two hand controllers from the host's joysticks and the C64 keyboard, as the MiSTer top (ColecoVision.sv, Control) builds
// them from its gamepads. The console selects the keypad half (ctrl_p5 low) or the joystick half (ctrl_p8 low) of a controller and reads
// p1..p4 and p6 (all active low).
//   joystick (C64 port 2 = player 1, port 1 = player 2; swapped by JOY_SWAP): up, down, left, right, fire = left button
//   keyboard, player 1's keypad: 0-9 the digit keys, * = the '*' key or F1, # = the pound key or F3; right button = SPACE
//   player 2's right button = RIGHT SHIFT; player 2 has no keypad on the keyboard
//   USB pads (pad1 = player 1, pad2 = player 2, not swapped; ORed with the above): 0 up, 1 down, 2 left, 3 right, 4 left fire, 5 right fire,
//   6 *, 7 #, 8..15 keypad 1..8
// C64 key index = column * 8 + row (1 = down). Written for this project (TREX), no upstream code.
`timescale 1ns / 1ps
module coleco_ctrl (
    input  wire [63:0] keys,
    input  wire [4:0]  joy1,                    // C64 port 1: 0 up, 1 down, 2 left, 3 right, 4 fire (1 = active)
    input  wire [4:0]  joy2,                    // C64 port 2
    input  wire        swap,
    input  wire [15:0] pad1,
    input  wire [15:0] pad2,
    input  wire [1:0]  p5_n,                    // console: keypad select (per player)
    input  wire [1:0]  p8_n,                    // console: joystick select
    output wire [1:0]  p1, p2, p3, p4, p6,
    output wire [7:0]  joy0_n,                  // the SG-1000's pads (cv_console joy0_i / joy1_i: active low; 0 right .. 3 up, 4 fire 1, 5 fire 2)
    output wire [7:0]  joy1_n
);
    wire [4:0] ja = (swap ? joy1 : joy2) | pad1[4:0];   // player 1: up, down, left, right, left fire
    wire [4:0] jb = (swap ? joy2 : joy1) | pad2[4:0];   // player 2

    // keypad bits of player 1: [0..9] digits, [10] *, [11] #
    wire [11:0] kp_k = {
        keys[48] | keys[5],                     // #
        keys[49] | keys[4],                     // *
        keys[32], keys[27], keys[24], keys[19], keys[16], keys[11], keys[8], keys[59], keys[56], keys[35]   // 9 .. 0
    };
    // the pads' keypad bits in the same order: [0] 0 (none on a pad), [1..8] 1..8, [9] 9 (none), [10] *, [11] #
    wire [11:0] kp_p1 = {pad1[7], pad1[6], 1'b0, pad1[15:8], 1'b0};
    wire [11:0] kp_p2 = {pad2[7], pad2[6], 1'b0, pad2[15:8], 1'b0};
    wire [11:0] kp_b = kp_p2;
    wire        b2_a = keys[60] | pad1[5];      // SPACE
    wire        b2_b = keys[52] | pad2[5];      // RIGHT SHIFT

    wire [11:0] kp_a = kp_k | kp_p1;

    function [3:0] kp_code(input [11:0] k);
        begin
            if      (k[0])  kp_code = 4'b0011;  // 0
            else if (k[1])  kp_code = 4'b1110;
            else if (k[2])  kp_code = 4'b1101;
            else if (k[3])  kp_code = 4'b0110;
            else if (k[4])  kp_code = 4'b0001;
            else if (k[5])  kp_code = 4'b1001;
            else if (k[6])  kp_code = 4'b0111;
            else if (k[7])  kp_code = 4'b1100;
            else if (k[8])  kp_code = 4'b1000;
            else if (k[9])  kp_code = 4'b1011;  // 9
            else if (k[10]) kp_code = 4'b1010;  // *
            else if (k[11]) kp_code = 4'b0101;  // #
            else            kp_code = 4'b1111;
        end
    endfunction

    // one controller: {p1, p2, p3, p4} and p6
    function [4:0] ctl(input p5n, input p8n, input [11:0] k, input b2, input [4:0] j);
        reg [3:0] c1, c2;
        reg       q1, q2;
        begin
            c1 = 4'b1111; c2 = 4'b1111; q1 = 1'b1; q2 = 1'b1;
            if (!p5n) begin c1 = kp_code(k); q1 = ~b2; end
            if (!p8n) begin c2 = ~{j[0], j[1], j[2], j[3]}; q2 = ~j[4]; end   // p1 up, p2 down, p3 left, p4 right
            ctl = {c1 & c2, q1 & q2};
        end
    endfunction
    // as the MiSTer top: ctl2 = ~{up, down, left, right} -> {p1, p2, p3, p4}
    wire [4:0] ca = ctl(p5_n[0], p8_n[0], kp_a, b2_a, ja);
    wire [4:0] cb = ctl(p5_n[1], p8_n[1], kp_b, b2_b, jb);
    assign {p1[0], p2[0], p3[0], p4[0], p6[0]} = ca;
    assign {p1[1], p2[1], p3[1], p4[1], p6[1]} = cb;

    // SG-1000 pads: joy_i = ~{0, 0, fire2, fire1, up, down, left, right}
    assign joy0_n = ~{2'b00, b2_a, ja[4], ja[0], ja[1], ja[2], ja[3]};
    assign joy1_n = ~{2'b00, b2_b, jb[4], jb[0], jb[1], jb[2], jb[3]};
endmodule
