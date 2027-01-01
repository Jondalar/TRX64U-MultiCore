#!/usr/bin/env python3
"""Vendor the GPL files of the T84 host boot app out of vendor/gideon (our copy of the Ultimate app's software).

host-app/software/<dir>/<file> is a byte-for-byte copy of
vendor/gideon/software/<dir>/<file> (licence headers untouched); the list is
host-app/vendor.list, one path relative to ultimate-app/software per line, and
host-app/PROVENANCE.md is generated from it. Third-party libraries (lwip, lvgl,
FreeRTOS, chan_fat, httpd) are not copied: host-app/software/<name> is a symlink
to vendor/gideon's copy.

  tools/hostapp_vendor.py scan     add every file the last build read (output/**/*.d) + build inputs
  tools/hostapp_vendor.py add F..  add files (paths relative to ultimate-app/software)
  tools/hostapp_vendor.py copy     copy the list, rewrite PROVENANCE.md
"""
import os, re, shutil, subprocess, sys, glob, hashlib

ROOT = os.path.realpath(os.path.join(os.path.dirname(__file__), ".."))
HA = os.path.join(ROOT, "host-app")
SUB = os.path.join(ROOT, "vendor/gideon")
SRC = os.path.join(SUB, "software")
DST = os.path.join(HA, "software")
LIST = os.path.join(HA, "vendor.list")
# copies changed after copying (a plain `copy` would overwrite them): path -> what was changed and why
MODIFIED = {
    "components/config.cc": "T163: ConfigBackend - with one set (host app) the stores live in the backend's file; the flash pages are only read, once, to take them over",
    "components/config.h": "T163: declares ConfigBackend, config_set_backend()",
    "io/c64/joystick_output.cc": "T228 R10: setPadPort(), the core application's pad service as a source of its own per port, ANDed into both ports' lines",
    "io/c64/joystick_output.h": "T228 R10: declares setPadPort() and the two sources",
    "io/c64/keyboard_c64.h": "KEYBOARD_C64_TIMER_SCAN also for -DTRX_HOSTAPP (taps shorter than one UI loop were lost); getch_nowait()",
    "io/c64/trx_io.cc": "T93: trx_io_alt_id, a core application's own ID besides \"TRX2\"; the host app never sets it",
    "io/c64/trx_io.h": "T93: declares trx_io_alt_id",
    "io/usb/usb_hid.cc": "T104.1 5.6: usb_hid_set_mouse_sink(), one hook per mouse report for the mouse library; T141: usb_hid_set_keyboard_sink(), the combined boot report per keyboard report; T156: usb_hid_set_pad_sink(), an interface that is neither keyboard nor mouse is offered to the gamepad library; no sink (host app): unchanged",
    "io/usb/usb_hid.h": "T104.1 5.6: declares the hook, usb_hid_set_mouse1_position(), usb_hid_set_joy1_output(); T141: the keyboard hook; T156: UsbPadSink, usb_hid_set_pad_sink()",
    "io/usb/keyboard_usb.cc": "T181: keyboard_usb_matrix_filter (the hotkey combination is the application's) and usb_usage_matrix_index(); T192.4: C= SPACE as KEY_CBM_SPACE; T333: a queued REST tap carries its own gap (restQueueTap with gap_ticks), REST's taps keep REST_TAP_GAP_TICKS",
    "io/usb/keyboard_usb.h": "T181: declares keyboard_usb_matrix_filter and usb_usage_matrix_index(); T333: RestTapEntry::gap_ticks, rest_tap_cur_gap and the restQueueTap overload with gap_ticks",
    "io/sd_card/sd_card.cc": "T139: the data CRC16 of every block / CID / CSD is checked and a damaged read is repeated (SD_READ_RETRIES); T149 D5: RW_SPEED 3 (12.5 MHz), RW_SPEED_IOB 1 (25 MHz) only where sdio_set_rw_speed sees SDIO_CAP_IOB; T322: multi-block reads (CMD18, CMD12) and writes (CMD25, CMD13, ACMD22) with SSn held, a lock of the card (read, write, init, CID/CSD, sync), the data response of every written block is looked at, CTRL_SYNC waits until the card is not busy, counters (sd_stats, sd_stats_text); T322 review: every command that moves data passes one gate (the sectors and the buffer of the running call), a failure after a full multi-block write is reported or the range is written again one sector at a time, no ACMD23, every wait is real time from the ITU millisecond timer, a card that is slow is left alone and never reset (busy_unknown, settle, open_write), CMD59 on by default where the gateware's CRC7 is right; T322 review 2: CMD12 that the card did not carry out (R1 bit 2 or 3) is sent again, a command refused with a CRC error is sent again (command()), a card left in a multi-block read or write is closed before CMD0 (abort_leftover), a CRC probe (CMD13) after CMD59, the size of a card above 32 GB (22 bit c_size, 64 bit product), CTRL_SYNC fails for a card that is gone or given up, get_drive_size waits for the end of busy, a card that still streams is stopped before the next command (open_read), the aborts of one call are limited by time (SD_ABORT_BUDGET_MS), init() says SD_STA_LOCKED when the lock was busy; T322 D3: the streaming block - one read of 0x1C at the start (init_card), the sample point search with CRC16-checked test reads (eng_search, eng_probe, eng_pick), reads and writes of whole runs through the engine with a bounce buffer for a buffer it cannot reach (eng_read, eng_write), every end of a run (SDIO_F_*), the step-down to 12.5 MHz after CRC errors (eng_stepdown), the engine counters and map in sd_stats_text",
    "io/sd_card/sd_card.h": "T139: declares read_once(), read_register(), SD_READ_RETRIES; T322: the commands, SD_MULTI_MIN and the multi-block members, set_multi_block(), set_write_crc(), sd_stats_text(); T322 review: the gate and the range of the running call, busy_unknown / open_write / write_crc_want, SD_ERR_*, ENTER_*, M_RANGE, ACMD23 removed; T322 review 2: command(), stop_card(), abort_leftover(), probe_crc(), is_dead(), open_read, SD_CMD_RETRIES, SD_ABORT_BUDGET_MS, SD_RETRY_MS, SD_STA_LOCKED; T322 D3: the engine members, SD_BOUNCE_SECTORS, SD_ENG_MAX_BLOCKS, SD_ENG_STEPDOWN_CRC, SD_STATS_TEXT_MAX, M_ENGINE",
    "io/sd_card/sdio.cc": "T139: sdio_read_block checks the CRC16 (sdio_crc16, SDIO_ERR_CRC), counters; uintptr_t for the alignment test; T149 D5: sdio_set_rw_speed (25 MHz only if the control register's bit 7 reads 1); T322: sdio_crc16 four bytes a step (the word loop of a block checks as it stores), sdio_hold_ss / wait_token / wait_ready / read_data / write_data / stop_transmission, sd_stats; sdio_write_block is replaced by write_data and wait_ready; T322 review: waits in milliseconds (getMsTimer), sdio_crc7_selftest, sdio_stop_transmission discards the stuff byte and checks the line is idle afterwards; T322 review 2: sdio_stop_transmission answers SDIO_ERR_REFUSED for an R1 that did not carry CMD12 out (CRC bit; illegal command with a line that is not idle); T322 D3: sdio_engine_present (the read of 0x1C), sdio_set_smp, sdio_dma_addr, sdio_engine_run (the registers of the streaming block, sleeps through a long run, aborts one that is stuck)",
    "io/sd_card/sdio.h": "T139: SDIO_ERR_CRC, sdio_crc16(), counters; SDIO_EXTERNAL_REGS lets a native test supply the registers; T149 D5: SDIO_CAP_IOB, sdio_set_rw_speed(); T322: declares them, SdStats and sd_stats, the error codes; T322 review: SD_BUSY_MS / SD_TOKEN_MS instead of poll counts, SDIO_ERR_STRAY, sdio_crc7_selftest(), the counters range_errors / stop_errors / busy_giveups; T322 review 2: SDIO_ERR_REFUSED, the counter cmd_retries; T322 D3: the registers and fault codes of the streaming block, SdEngine, the engine counters in SdStats",
    "io/sd_card/sdcard_manager.cc": "T415: follow(), the root entry SD is hidden while the slot is empty; T322 review 2: a card the driver gave up (is_dead) is taken out of the file system and started again every SD_RETRY_MS while it is in (e_device_error), the observers are told once, a start that did not get the lock of the card (SD_STA_LOCKED) is not an error of the card",
    "io/sd_card/sdcard_manager.h": "T322 review 2: err_ms, err_told, now_ms(); T415: declares follow(), tell()",
    "filesystem/partition.cc": "T322 review 2: read() and write() bound sector + count to the partition and refuse a sum that wraps the 32 bits of a sector address (the SD driver takes the sectors it is given)",
    "io/rtc/rtc_dummy.cc": "T164 D1: get_fat_time() of a clock that is not set (1970, negative year) reads 1980-01-01 00:00:00, not a wrapped 2097",
    "io/rtc/timezones.cc": "T164 D1: every zone carries its own DST rule (IANA tzdata, POSIX form); Gideon's table gave all zones the US rule",
    "io/wifi/wifi.cc": "T184: -DTRX_HOSTAPP leaves out the U64Config power-mode store and low-voltage message and the Browsable access-point list, connectWithFeedback (the host page reads wifi_aps and getConnectionFeedback() itself)",
    "io/wifi/wifi.h": "T184 D4: connectWithFeedback (popup + progress box of the Ultimate menu) is left out with -DTRX_HOSTAPP",
    "io/wifi/esp32.h": "T184: no menu.h (the Ultimate menu classes are not in the host or core app; nothing in esp32.h or esp32.cc uses them)",
    "io/network/network_esp32.cc": "T184: -DTRX_HOSTAPP leaves out the tree browser, popups and string boxes of the Ultimate menu (getDisplayString, context actions, AP list/enter); the settings store, effectuate_settings and on_edit are unchanged",
    "io/network/network_esp32.h": "T184: declares only what network_esp32.cc keeps with -DTRX_HOSTAPP",
    "filesystem/blockdev_flash.cc": "T139: write() erases every sector of the run, not only the first (FatFS writes runs of sectors; the rest was programmed over old data)",
    "filemanager/file_device.cc": "T111: a list of all FileDevices and find(name); release_volume(), the unmount the format needs (detach_disk is not changed)",
    "filemanager/file_device.h": "T111: declares them and get_block_device()",
    "filemanager/filemanager.cc": "T415: walk_directory(all) leaves a hidden drive of the root out; T327: count_open_writes(), the files under a path that are open for writing (the flash drive's repairs refuse while an FTP upload is open); T352 D2: RemoteWindow, the global lock is off while a remote drive's call is under way (a mount is made once, fclose_impl); T352 D3: set_private_file, fopen_private; T352 F4: fclose returns the result of the close (save_file passes it on), F9: FsHold keeps a remote drive for the whole listing; T367: is_open_for_writing(), fopen_sole(), one writer per file; T360: both by a whole path, and a file that is open for writing is neither renamed nor deleted (FR_LOCKED); T358 review: get_directory and walk_directory return the error of a folder that could not be read to its end, on every drive; hold_paths(), the folders only one task may change (a move of the MultiCore folder); T360 D17: set_guard_rule, is_own_path, a file everybody reads and only the host's own code changes (the access key), rename_private, the names looked at again after the walk; T393: walk_directory's `all` (hidden and private entries too, for a folder's copy, move and delete)",
    "network/ftpd.cc": "T358 review: a listing that is not complete ends with 451, not 226, and MKD and RMD in a folder that the board moves with 450; T352 F4: an upload to a network drive whose last block was lost does not get 226; T367: a file that something else on the machine writes is refused",
    "network/vfs.cc": "T358 review: vfs_opendir notes that a folder was not read to its end; T352 F4: vfs_close returns the result of the close; T367: vfs_open_elsewhere(), a file is opened for writing with fopen_sole()",
    "network/vfs.h": "T358 review: vfs_dir::cut; T352 F4: declares vfs_close with a result; T367: declares vfs_open_elsewhere()",
    "filemanager/filemanager.h": "T358 review: declares hold_paths(); T327: declares count_open_writes(); T352: the lock's owner and depth, release_all, RemoteWindow, fclose_impl, set_private_file, fopen_private (FM_HOSTED_LOCK: the tests' pthread lock); T367: declares is_open_for_writing(), fopen_sole(); T360: both by a whole path; T360 D17: declares set_guard_rule, is_own_path, rename_private",
    "filesystem/file_system.h": "T352 D2: is_remote(), acquire(), release(): a file system whose calls wait for a server (a network drive)",
    "network/config/lwipopts.h": "T352 step 2: TCP_WND 10 x TCP_MSS (14,600 bytes, was 7,300) for the network drives",
    "lvgl_port/trx_lv_port.cc": "T101: UI_RES (scale and PX_POS from the build); T93 D9: trx_lv_suspend() / trx_lv_resume(), the layer handed to a core's picture and back; 5.14: trx_lv_refresh_now()",
    "system/iomap.h": "T239.3 P1-2: on RISC-V IOBASE is the linker symbol __iobase (the link fragment of tools/descrec.py ldfrag), no -D and no default; a host build includes hostio.h, generated by `tools/descrec.py hostio` from the same fragment (tests/hostgen.sh)",
    "system/u2p.h": "T239.3 P1-2: on RISC-V U2P_IO_BASE is the linker symbol __u2p_io_base (the link fragment of tools/descrec.py ldfrag), no -D and no default; a host build includes hostio.h, generated by `tools/descrec.py hostio` from the same fragment (tests/hostgen.sh)",
    "lvgl_port/trx_lv_port.h": "T93 D9 and 5.14: declares them; T101: UI_RES, TRX_LV_SCALE/X0/Y0",
}
THIRD = {"lwip", "lvgl", "FreeRTOS", "chan_fat", "httpd"}
OWN = {"netshare"}        # T352: the network drives (the Share, the NFS client, the drive adapter) are ours; every other directory of host-app/software is a copy (the host app proper is host/app, T239.6)
EXTRA_TARGET = ["target/common/environment.mk", "target/common/rules.mk", "target/common/gcc.mk",
                "target/common/ld.mk", "target/libs/riscv/lwip/makefile", "target/libs/riscv/lvgl/makefile",
                "target/u64ii/riscv/ultimate/Makefile", "target/u64ii/riscv/ultimate/linker.x"]


def read_list():
    return [l.strip() for l in open(LIST)] if os.path.exists(LIST) else []


def write_list(items):
    open(LIST, "w").write("".join(i + "\n" for i in sorted(set(items)) if i))


def scan():
    items = set(read_list())
    for d in glob.glob(os.path.join(HA, "target/**/output/**/*.d"), recursive=True):
        text = open(d).read().replace("\\\n", " ")
        for tok in text.split():
            if tok.endswith(":"):
                continue
            m = re.search(r".*software/(.+)$", os.path.normpath(os.path.join(os.path.dirname(d), "..", tok)) if not tok.startswith("/") else tok)
            if not m:
                continue
            rel = m.group(1)
            top = rel.split("/")[0]
            if top in THIRD or top in OWN:
                continue
            if os.path.isfile(os.path.join(SRC, rel)):
                items.add(rel)
    write_list(items)
    print(len(items), "files in", LIST)


def copy():
    items = read_list()
    for top in os.listdir(DST):
        p = os.path.join(DST, top)
        if top in THIRD or top in OWN:
            continue
        if os.path.islink(p):
            os.unlink(p)
        elif os.path.isdir(p):
            shutil.rmtree(p)
    for rel in items:
        # tools/... are build tools at the root of vendor/gideon; everything else is under software/
        s, d = (os.path.join(SUB, rel), os.path.join(HA, rel)) if rel.startswith("tools/") else \
               (os.path.join(SRC, rel), os.path.join(DST, rel))
        os.makedirs(os.path.dirname(d), exist_ok=True)
        shutil.copy2(s, d)
        if rel in MODIFIED:
            subprocess.check_call(["patch", "-s", d, os.path.join(HA, "patches", rel.replace("/", "_") + ".patch")])
    sha = re.search(r"\| 1541ultimate \| ([0-9a-f]{40}) \|", open(os.path.join(SUB, "VENDOR.md")).read()).group(1)
    out = ["# Provenance of host-app (T84)\n\n",
           "Everything under `host-app/software/<dir>/` is a byte-for-byte copy of "
           "`vendor/gideon/software/<dir>/` (Ultimate app, GPL-3.0, Gideon Zweijtzer and contributors; "
           "licence headers untouched), vendor/gideon is the 1541ultimate fork at commit `%s`, made by `tools/hostapp_vendor.py copy` from "
           "`vendor.list`. `target/` holds the Makefiles derived from `target/common`, `target/libs/riscv/{lwip,lvgl}` "
           "and `target/u64ii/riscv/ultimate` of the same commit (trimmed, the C64 side removed).\n\n" % sha,
           "Not copied, linked to vendor/gideon's copy (third-party, own licences): "
           + ", ".join("`software/%s`" % t for t in sorted(THIRD)) + ".\n\n",
           "Own code (this repo's licence): `host/app/` (the host core's libraries and TOML B, T239.6), `coreapp/` (T93, built on this base), `tools/cor_pack.py`, `tools/build_hostapp.sh`, `tools/build_coreapp.sh`.\n\n",
           "| File (under host-app/) | Origin (under vendor/gideon/) | sha256 (first 12) |\n|---|---|---|\n"]
    for rel in items:
        tool = rel.startswith("tools/")
        h = hashlib.sha256(open(os.path.join(SUB if tool else SRC, rel), "rb").read()).hexdigest()[:12]
        out.append("| `%s` | `%s%s` | %s%s |\n" % (rel if tool else "software/" + rel, "" if tool else "software/", rel, h,
                   " (MODIFIED: %s)" % MODIFIED[rel] if rel in MODIFIED else ""))
    open(os.path.join(HA, "PROVENANCE.md"), "w").write("".join(out))
    print(len(items), "files copied")


if __name__ == "__main__":
    c = sys.argv[1] if len(sys.argv) > 1 else ""
    if c == "scan":
        scan()
    elif c == "add":
        write_list(read_list() + sys.argv[2:])
    elif c == "copy":
        copy()
    else:
        print(__doc__)
