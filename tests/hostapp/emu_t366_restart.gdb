# riscv32-unknown-elf-gdb-py3 -batch -x emu_t366_restart.gdb app.elf > off.txt: the offsets emu_t366_restart.py needs (a name the application does not have ends the script: each core has its own)
set pagination off
set language c++
printf "off ctx_drive %u\n", (unsigned)&((CoreCtx*)0)->drive
python
import gdb
for n, e in (("drv_gcr", "&((CbmDrive*)0)->gcr_"), ("drv_failed", "&((CbmDrive*)0)->failed_tr_"), ("gcr_tracks", "&((GcrImage*)0)->tracks"), ("win_dirty", "&((WinSlot*)0)->dirty"),
             ("win_ndirty", "&((WinSlot*)0)->ndirty"), ("sec_unsynced", "&((SecUnit*)0)->unsynced")):
    try:
        print("off %s %d" % (n, int(gdb.parse_and_eval("(unsigned)" + e))))
    except gdb.error as x:
        print("no %s: %s" % (n, x))
end
