// The host's C64 key matrix (keys[col * 8 + row], 1 = down) into the Microbee's 64-key matrix (microbee_kbd.v numbering, 1 = down).
// Written for this project (TREX), after the MEGA65 port's CORE/vhdl/keyboard.vhd (same author's mapping): the C64 matrix index is the
// MEGA65 key number 0-63, so its table carries over. The C64U keyboard has no ESC, TAB, CAPS LOCK or separate up / left cursor keys:
//   F1 = ESC, F3 = TAB, F7 = LOCK (the Microbee's LOCK is a momentary key; the software toggles), F5 = LF, CLR/HOME = LF as well,
//   SHIFT + CRSR right/down = left/up (C64 style), RUN/STOP = BREAK, INST/DEL = BS, left arrow = DEL, pound = \, up arrow = ^.
// Symbolic (1): the symbol keys give what the C64 keycap says (SHIFT forced on / off where the Microbee needs it); positional (0): the
// key in the same place, SHIFT never changed. Joystick (joy_en): either joystick (fire, right, left, down, up, 1 = active) drives the
// cursor keys and SPACE.
`timescale 1ns / 1ps
module mbee_keys (
    input  wire        clk,
    input  wire [63:0] keys,
    input  wire        symbolic,
    input  wire        joy_en,
    input  wire [4:0]  joy,                       // both ports OR-ed
    output reg  [63:0] matrix = 64'd0
);
    // C64 / MEGA65 key numbers
    localparam K_INSDEL = 0, K_RETURN = 1, K_CRSR_R = 2, K_F7 = 3, K_F1 = 4, K_F3 = 5, K_F5 = 6, K_CRSR_D = 7,
               K_3 = 8, K_W = 9, K_A = 10, K_4 = 11, K_Z = 12, K_S = 13, K_E = 14, K_LSHIFT = 15,
               K_5 = 16, K_R = 17, K_D = 18, K_6 = 19, K_C = 20, K_F = 21, K_T = 22, K_X = 23,
               K_7 = 24, K_Y = 25, K_G = 26, K_8 = 27, K_B = 28, K_H = 29, K_U = 30, K_V = 31,
               K_9 = 32, K_I = 33, K_J = 34, K_0 = 35, K_M = 36, K_K = 37, K_O = 38, K_N = 39,
               K_PLUS = 40, K_P = 41, K_L = 42, K_MINUS = 43, K_DOT = 44, K_COLON = 45, K_AT = 46, K_COMMA = 47,
               K_POUND = 48, K_STAR = 49, K_SEMI = 50, K_HOME = 51, K_RSHIFT = 52, K_EQUAL = 53, K_UPARR = 54, K_SLASH = 55,
               K_1 = 56, K_LARR = 57, K_CTRL = 58, K_2 = 59, K_SPACE = 60, K_CBM = 61, K_Q = 62, K_STOP = 63;
    // Microbee matrix
    localparam M_AT = 0, M_LBRACK = 27, M_BSLASH = 28, M_RBRACK = 29, M_CARET = 30, M_DEL = 31, M_0 = 32,
               M_COLON = 42, M_SEMI = 43, M_COMMA = 44, M_MINUS = 45, M_DOT = 46, M_SLASH = 47,
               M_ESC = 48, M_BS = 49, M_TAB = 50, M_LF = 51, M_CR = 52, M_LOCK = 53, M_BREAK = 54, M_SPACE = 55,
               M_UP = 56, M_CTRL = 57, M_DOWN = 58, M_LEFT = 59, M_RIGHT = 62, M_SHIFT = 63;

    function integer letter(input integer n);     // A..Z -> C64 key number
        case (n)
            0: letter = K_A;  1: letter = K_B;  2: letter = K_C;  3: letter = K_D;  4: letter = K_E;  5: letter = K_F;
            6: letter = K_G;  7: letter = K_H;  8: letter = K_I;  9: letter = K_J; 10: letter = K_K; 11: letter = K_L;
           12: letter = K_M; 13: letter = K_N; 14: letter = K_O; 15: letter = K_P; 16: letter = K_Q; 17: letter = K_R;
           18: letter = K_S; 19: letter = K_T; 20: letter = K_U; 21: letter = K_V; 22: letter = K_W; 23: letter = K_X;
           24: letter = K_Y; default: letter = K_Z;
        endcase
    endfunction
    function integer digit(input integer n);
        case (n)
            0: digit = K_0; 1: digit = K_1; 2: digit = K_2; 3: digit = K_3; 4: digit = K_4;
            5: digit = K_5; 6: digit = K_6; 7: digit = K_7; 8: digit = K_8; default: digit = K_9;
        endcase
    endfunction

    reg [63:0] k = 64'd0;
    integer i;
    reg [63:0] m;
    reg        shift_phys, force_on, force_off;
    always @(posedge clk) begin
        k <= keys;
        m = 64'd0;
        force_on = 1'b0;
        force_off = 1'b0;
        shift_phys = k[K_LSHIFT] | k[K_RSHIFT];
        for (i = 0; i < 26; i = i + 1) m[1 + i] = k[letter(i)];
        for (i = 0; i < 10; i = i + 1) m[M_0 + i] = k[digit(i)];
        m[M_AT]     = k[K_AT];
        m[M_CARET]  = k[K_UPARR];
        m[M_BSLASH] = k[K_POUND];
        m[M_COMMA]  = k[K_COMMA];
        m[M_DOT]    = k[K_DOT];
        m[M_SLASH]  = k[K_SLASH];
        m[M_MINUS]  = k[K_MINUS];
        m[M_DEL]    = k[K_LARR];
        m[M_ESC]    = k[K_F1];
        m[M_BS]     = k[K_INSDEL];
        m[M_TAB]    = k[K_F3];
        m[M_LF]     = k[K_HOME] | k[K_F5];
        m[M_CR]     = k[K_RETURN];
        m[M_BREAK]  = k[K_STOP];
        m[M_SPACE]  = k[K_SPACE];
        m[M_CTRL]   = k[K_CTRL];
        m[M_LOCK]   = k[K_F7];
        // cursor keys: SHIFT + right / down is left / up, and the SHIFT is not passed on with it
        m[M_RIGHT] = k[K_CRSR_R] & ~shift_phys;
        m[M_DOWN]  = k[K_CRSR_D] & ~shift_phys;
        m[M_LEFT]  = k[K_CRSR_R] & shift_phys;
        m[M_UP]    = k[K_CRSR_D] & shift_phys;
        if ((k[K_CRSR_R] | k[K_CRSR_D]) & shift_phys) force_off = 1'b1;
        if (symbolic) begin
            if (shift_phys) begin
                m[M_LBRACK] = m[M_LBRACK] | k[K_COLON];          // SHIFT + : = [
                m[M_RBRACK] = m[M_RBRACK] | k[K_SEMI];           // SHIFT + ; = ]
                if (k[K_COLON] | k[K_SEMI]) force_off = 1'b1;
            end else begin
                m[M_COLON] = m[M_COLON] | k[K_COLON];
                m[M_SEMI]  = m[M_SEMI]  | k[K_SEMI];
            end
            m[M_COLON] = m[M_COLON] | k[K_STAR];                 // * = SHIFT + :
            m[M_SEMI]  = m[M_SEMI]  | k[K_PLUS];                 // + = SHIFT + ;
            m[M_MINUS] = m[M_MINUS] | k[K_EQUAL];                // = = SHIFT + -
            if (k[K_STAR] | k[K_PLUS] | k[K_EQUAL]) force_on = 1'b1;
        end else begin
            m[M_COLON] = m[M_COLON] | k[K_COLON] | k[K_STAR];
            m[M_SEMI]  = m[M_SEMI]  | k[K_SEMI]  | k[K_PLUS];
            m[M_MINUS] = m[M_MINUS] | k[K_EQUAL];
            force_off = 1'b0;
        end
        m[M_SHIFT] = force_on ? 1'b1 : force_off ? 1'b0 : shift_phys;
        if (joy_en) begin
            m[M_UP]    = m[M_UP]    | joy[0];
            m[M_DOWN]  = m[M_DOWN]  | joy[1];
            m[M_LEFT]  = m[M_LEFT]  | joy[2];
            m[M_RIGHT] = m[M_RIGHT] | joy[3];
            m[M_SPACE] = m[M_SPACE] | joy[4];
        end
        matrix <= m;
    end
endmodule
