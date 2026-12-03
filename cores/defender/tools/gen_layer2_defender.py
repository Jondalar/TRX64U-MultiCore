#!/usr/bin/env python3
"""Generate cores/defender/layer2_defender.v from cores/vc20/layer2_vc20.v (same port list as layer2.v).
Usage: gen_layer2_defender.py <repo root>   (writes cores/defender/layer2_defender.v)
Every edit must match exactly once; afterwards every output port must be driven exactly once."""
import re, sys, os

root = sys.argv[1]
src = open(os.path.join(root, 'cores/vc20/layer2_vc20.v')).read()

def once(t, pat, rep, name, flags=re.S):
    t2, n = re.subn(pat, rep, t, flags=flags)
    if n != 1:
        sys.exit(f'gen_layer2_defender: {name}: {n} matches')
    return t2

t = src
t = once(t, r'^// T83: the VC-20 core.*?`timescale', (
    "// The Defender core (Williams 1980, Dar's MiSTer Arcade-Defender machine, cores/defender/rtl, licences: NOTICE there) as a\n"
    "// layer-2 module of the TRX64 Ultimate DFX design. Same ports as layer2.v; generated from cores/vc20/layer2_vc20.v by\n"
    "// gen_layer2_defender.py. No drive, no IEC bus, no cassette: those outputs sit at the idle values (as layer2_apple2.v).\n"
    "// The picture goes into the frame buffer of the host's pixel layer through e_* (def_pixw); pix_* is the idle raster.\n"
    "`timescale"), 'header')
t = once(t, r'module layer2_vc20 #\(', 'module layer2_defender #(', 'module')
# body: everything between the port list and the idle values block is replaced
t = once(t, r'(\n\);\n).*?(    // idle values of everything)', r'''\1
    wire d_halted, d_running;
    def_core dc (
        .sys_clk(sys_clk), .sys_rst(sys_rst), .cpu_clk(cpu_clk), .mclk(mclk), .sysmode(vmode_sys),
        .reset_req(core_reset_req), .halt_req(c64_halt_req | machine_ctl[1] | app_stop | mc_halt_s[1]), .halted(d_halted), .running(d_running),
        .keys(c64_keys), .joy1(c64_joy1), .joy2(c64_joy2),
        .dma_req_tgl(dma_req_tgl), .dma_addr(dma_addr), .dma_we(dma_we), .dma_wdata(dma_wdata), .dma_rom(dma_rom),
        .dma_done_tgl(dma_done_tgl), .dma_rdata(dma_rdata_q),
        .pix_color(pix_color), .pix_x(pix_x), .pix_y(pix_y), .audio_l(audio_l), .audio_r(audio_r),
        .cw_we(cw_we), .cw_re(cw_re), .cw_addr(cw_addr), .cw_wdata(cw_wdata), .cw_rdata(cw_rdata),
        .cw_ack(cw_ack), .cw_irq(cw_irq),
        .px_we(px_we), .px_re(px_re), .px_rdata(px_rdata), .px_ev_vsync(px_ev_vsync), .px_ev_flip(px_ev_flip),
        .build(usr_access), .ddr_cal(ddr_cal),
        .dbg_re(dbg_re && dbg_trx_sel), .dbg_addr(dbg_addr[11:0]), .j_rdata(trx_j_rdata), .j_rvalid(trx_j_rvalid),
        .ui_clk(ui_clk), .ui_rst(ui_rst),
        .e_addr(e_addr), .e_cmd(e_cmd), .e_en(e_en), .e_rdy(e_rdy), .e_wdf_data(e_wdf_data), .e_wdf_mask(e_wdf_mask),
        .e_wdf_wren(e_wdf_wren)
    );
    assign c64_halted = d_halted;
    assign c64_leds = {4'b0000, d_running};

    // the app's DMA window is handled inside the core (def_win): the host's second memory port is not used
    assign win_port_use = 1'b0;
    assign win_port_addr = 16'd0;
    assign win_port_rom = 1'b0;
    assign win_port_we = 1'b0;
    assign win_port_wdata = 8'd0;
    assign ram_rdata = 8'd0;

    // no 1541, no IEC bus (as layer2_apple2.v): the register buses are acknowledged and read 0
    reg drv_ack_r = 1'b0, gcr_ack_r = 1'b0;
    always @(posedge cpu_clk) begin
        drv_ack_r <= drv_io_rd | drv_io_wr;
        gcr_ack_r <= gcr_io_rd | gcr_io_wr;
    end
    assign drv_io_ack = drv_ack_r;
    assign gcr_io_ack = gcr_ack_r;
    assign drv_io_rdata = 8'd0;
    assign gcr_io_rdata = 8'd0;
    assign drv_io_nc = 1'b0;
    assign gcr_io_nc = 1'b0;
    assign drv_tgl = 1'b0;
    assign drv_addr = 26'd0;
    assign drv_be = 4'd0;
    assign drv_we = 1'b0;
    assign drv_wdata = 32'd0;
    assign drv_clk_o = 1'b1;
    assign drv_data_o = 1'b1;
    assign drive_dbg = 256'd0;
    assign drive_leds_n = 3'b111;
    assign c64_atn_o = 1'b1;
    assign c64_clk_o = 1'b1;
    assign c64_data_o = 1'b1;
    assign IEC_ATN_O = 1'b0;
    assign IEC_CLOCK_O = 1'b0;
    assign IEC_DATA_O = 1'b0;

\2''', 'body')
# the cassette block of the VC-20 -> released pins
t = once(t, r'    // the cassette port \(T214\).*?assign c2n_sense_o = 1\'b0;\n', '''    // the cassette port: every pin released
    assign c2n_motor_en = 1'b0;
    assign c2n_motor_o = 1'b0;
    assign c2n_read_en = 1'b0;
    assign c2n_read_o = 1'b0;
    assign c2n_sense_o = 1'b0;
    assign c2n_write_en = 1'b0;
    assign c2n_write_o = 1'b0;
''', 'cassette')
t = t.replace('the VC-20 does not use', 'Defender does not use')
code = re.sub(r'//[^\n]*', '', t)
if 'vc20' in code.lower() or 'vc_' in code:
    sys.exit('gen_layer2_defender: VC-20 leftovers: ' + ', '.join(sorted(set(re.findall(r'\w*vc\w*', code, re.I)))))

# check: every output port driven exactly once (assign, or a connection of the core instance)
outs = re.findall(r'^\s*output\s+wire\s+(?:signed\s+)?(?:\[[^\]]+\]\s*)?(\w+)', t, re.M)
body = t[t.index('\n);\n'):]
bad = []
for o in outs:
    n = len(re.findall(r'assign\s+' + o + r'\s*=', body)) + len(re.findall(r'\.\w+\(' + o + r'\)', body))
    if n != 1:
        bad.append(f'{o}:{n}')
if bad:
    sys.exit('gen_layer2_defender: outputs not driven exactly once: ' + ' '.join(bad))
dst = os.path.join(root, 'cores/defender/layer2_defender.v')
os.makedirs(os.path.dirname(dst), exist_ok=True)
open(dst, 'w').write(t)
print(f'gen_layer2_defender: {len(outs)} outputs, each driven once -> {dst}')
