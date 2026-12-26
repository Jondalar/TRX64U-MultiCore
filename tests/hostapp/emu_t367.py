#!/usr/bin/env python3
"""T367 S11: a real FTP client against the host application's FTP server in ue2emu (tests/hostapp/emu_t367.sh starts the emulator).

  emu_t367.py run PORT OUTDIR      curl -C - for a broken download and a broken upload, curl -a, and raw commands (ftplib) for STOR after REST over a longer file,
                                   REST beyond the size, REST kept over PASV, APPE, FEAT; writes OUTDIR/exp/<name>: what the medium has to hold at the end
  emu_t367.py check SD.IMG OUTDIR  reads the files back from the SD card image and compares them byte by byte with OUTDIR/exp
Exit 0 = all PASS."""
import ftplib
import io
import os
import random
import socket
import subprocess
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "updater"))
fails = 0


def check(ok, what):
    global fails
    print(("PASS " if ok else "FAIL ") + what, flush=True)
    if not ok:
        fails += 1
    return ok


def data(n, seed):
    return random.Random(seed).randbytes(n)


def wait_ftp(port, secs=240):
    end = time.time() + secs
    while time.time() < end:
        try:
            s = socket.create_connection(("127.0.0.1", port), timeout=5)
            s.settimeout(8)
            line = s.recv(200)
            s.close()
            if line.startswith(b"220"):
                return True
        except OSError:
            pass
        time.sleep(2)
    return False


def run(port, out):
    exp = os.path.join(out, "exp")
    os.makedirs(exp, exist_ok=True)
    tmp = os.path.join(out, "tmp")
    os.makedirs(tmp, exist_ok=True)
    if not check(wait_ftp(port), "the FTP server answers 220 on the forwarded port"):
        return
    A, B = data(600000, 1), data(5000, 2)

    def put(name, b):
        open(os.path.join(tmp, name), "wb").write(b)
        return os.path.join(tmp, name)

    def url(n):
        return "ftp://127.0.0.1:%d/SD/%s" % (port, n)

    def curl(*a):
        return subprocess.run(["curl", "-s", "--ftp-skip-pasv-ip", "--disable-epsv", "--connect-timeout", "30"] + list(a), capture_output=True).returncode

    def ftp():
        f = ftplib.FTP(timeout=120)
        f.connect("127.0.0.1", port)
        f.login()
        f.cwd("/SD")
        return f

    def size(f, n):
        for _ in range(5):
            try:
                return int(f.sendcmd("SIZE " + n).split()[1])
            except ftplib.error_temp:       # 450: an upload of this file still receives
                pass
            except ftplib.error_perm:
                return None
        return None

    def expect(name, b):
        open(os.path.join(exp, name), "wb").write(b)

    # the source file, by plain curl
    rc = curl("-T", put("A.BIN", A), url("A.BIN"))
    f = ftp()
    check(rc == 0 and size(f, "A.BIN") == len(A), "curl -T uploads A.BIN (rc %s, size %s)" % (rc, size(f, "A.BIN")))
    expect("A.BIN", A)
    resp = f.sendcmd("FEAT")
    check("REST STREAM" in resp and " SIZE" in resp, "FEAT lists REST STREAM and SIZE")

    # a broken download, resumed by curl -C -
    part = os.path.join(tmp, "part.bin")
    if os.path.exists(part):
        os.remove(part)
    rc = curl("--limit-rate", "100k", "--max-time", "3", "-o", part, url("A.BIN"))
    n = os.path.getsize(part) if os.path.exists(part) else 0
    check(0 < n < len(A), "the download broke off by itself (curl rc %s, %d of %d bytes)" % (rc, n, len(A)))
    rc = curl("-C", "-", "-o", part, url("A.BIN"))
    check(rc == 0 and open(part, "rb").read() == A, "curl -C - completes the download byte by byte (rc %s, %d bytes)" % (rc, os.path.getsize(part)))

    # a broken upload, resumed by curl -C - (APPE after SIZE)
    src = put("UP.BIN", A)
    rc = curl("-T", src, "--limit-rate", "100k", "--max-time", "3", url("UP.BIN"))
    n = size(f, "UP.BIN") or 0
    check(0 < n < len(A), "the upload broke off, the part is on the card (curl rc %s, %d of %d bytes)" % (rc, n, len(A)))
    rc = curl("-T", src, "-C", "-", url("UP.BIN"))
    check(rc == 0 and size(f, "UP.BIN") == len(A), "curl -T -C - completes the upload (rc %s, size %s)" % (rc, size(f, "UP.BIN")))
    expect("UP.BIN", A)

    # curl -a
    k = 250000
    rc1 = curl("-T", put("head.bin", A[:k]), url("AP.BIN"))
    rc2 = curl("-a", "-T", put("tail.bin", A[k:]), url("AP.BIN"))
    check(rc1 == 0 and rc2 == 0 and size(f, "AP.BIN") == len(A), "curl -a appends the tail (rc %s %s, size %s)" % (rc1, rc2, size(f, "AP.BIN")))
    expect("AP.BIN", A)

    # STOR after REST n over a longer file: not emptied, exactly n + received, the old tail cut (FatFs f_lseek, f_truncate)
    f.storbinary("STOR R.BIN", io.BytesIO(A[:200000]))
    f.storbinary("STOR R.BIN", io.BytesIO(B), rest=100000)
    want = A[:100000] + B
    check(size(f, "R.BIN") == len(want), "STOR after REST 100000 over 200000 bytes: size %s, wanted %d" % (size(f, "R.BIN"), len(want)))
    expect("R.BIN", want)
    got = bytearray()
    f.retrbinary("RETR R.BIN", got.extend)
    check(bytes(got) == want, "R.BIN read back by FTP equals the first 100000 bytes + the new 5000")

    # a position beyond the size, and the largest ones
    for pos in (len(want) + 1, 4294967296):
        host, p = f.makepasv()
        try:
            f.sendcmd("REST %d" % pos)
            r = f.sendcmd("STOR R.BIN")
            check(False, "REST %d + STOR was answered %s" % (pos, r))
        except ftplib.error_perm as e:
            check(str(e).startswith("554"), "REST %d + STOR is refused: %s" % (pos, e))
        try:
            f.sendcmd("REST %d" % pos)
            r = f.sendcmd("RETR R.BIN")
            check(False, "REST %d + RETR was answered %s" % (pos, r))
        except ftplib.error_perm as e:
            check(str(e).startswith("554"), "REST %d + RETR is refused: %s" % (pos, e))
    check(size(f, "R.BIN") == len(want), "the refused uploads changed nothing")

    # REST kept over PASV (the order of some clients), and the positions around the clusters (2 KiB) and the buffer (8 KiB)
    f.sendcmd("REST 1000")
    conn = f.transfercmd("RETR R.BIN")
    got = bytearray()
    while True:
        b = conn.recv(8192)
        if not b:
            break
        got.extend(b)
    conn.close()
    f.voidresp()
    check(bytes(got) == want[1000:], "REST 1000, PASV, RETR sends from byte 1000 (%d bytes)" % len(got))
    for pos in (2047, 2048, 2049, 4096, 8191, 8192, 65535, 65536, len(want) - 1, len(want)):
        got = bytearray()
        f.retrbinary("RETR R.BIN", got.extend, rest=pos)
        check(bytes(got) == want[pos:], "RETR from %d: %d bytes" % (pos, len(got)))

    # APPE on a missing and an existing file
    f.storbinary("APPE N.BIN", io.BytesIO(B))
    f.storbinary("APPE N.BIN", io.BytesIO(A[:3000]))
    check(size(f, "N.BIN") == len(B) + 3000, "APPE on a missing file, then on it: size %s" % size(f, "N.BIN"))
    expect("N.BIN", B + A[:3000])

    # one writer per file: a second session on an upload that receives is refused, whatever it wants of the file, and the upload is whole
    up = ftp()
    conn = up.transfercmd("STOR LIVE.BIN")
    stop = threading.Event()

    def feed():
        k = 0
        while k < len(A):
            conn.sendall(A[k:k + 2000])
            k += 2000
            if not stop.is_set():
                time.sleep(0.05)
        conn.close()
    t = threading.Thread(target=feed)
    t.start()
    time.sleep(0.5)
    for name, act in (("SIZE", lambda: f.sendcmd("SIZE LIVE.BIN")), ("STOR", lambda: f.storbinary("STOR LIVE.BIN", io.BytesIO(B))),
                      ("STOR after REST", lambda: f.storbinary("STOR LIVE.BIN", io.BytesIO(B), rest=10)), ("APPE", lambda: f.storbinary("APPE live.bin", io.BytesIO(B))),
                      ("DELE", lambda: f.delete("LIVE.BIN")), ("RNFR", lambda: f.sendcmd("RNFR LIVE.BIN"))):
        try:
            r = act()
            check(False, "%s of a file that is being uploaded was answered %s" % (name, r))
        except ftplib.error_temp as e:
            check(str(e).startswith("450") and t.is_alive(), "%s of a file that is being uploaded: %s" % (name, e))
    stop.set()
    t.join()
    r = up.voidresp()
    check(r.startswith("226") and size(f, "LIVE.BIN") == len(A), "the upload under the refused commands is whole: %s, size %s" % (r, size(f, "LIVE.BIN")))
    expect("LIVE.BIN", A)
    up.quit()

    # the reconnect: a client that is gone without a word (its sockets stay open and silent here) and comes back with a new session
    for name, resume in (("BACK1.BIN", "STOR"), ("BACK2.BIN", "APPE")):
        old = ftp()
        oldconn = old.transfercmd("STOR " + name)
        oldconn.sendall(A[:200000])
        time.sleep(1)
        t0 = time.time()
        n = size(f, name)
        f.storbinary("%s %s" % (resume, name), io.BytesIO(A[n or 0:]), rest=n if resume == "STOR" else None)
        dt = time.time() - t0
        check(n == 200000 and size(f, name) == len(A), "%s after the reconnect continues at %s, size %s, SIZE and upload %.1f s" % (resume, n, size(f, name), dt))
        expect(name, A)
        try:
            r = old.voidresp()
            check(False, "the old session was answered %s" % r)
        except ftplib.error_temp as e:
            check(str(e).startswith("426"), "the old session: %s" % e)
        oldconn.close()
        old.close()
    f.quit()


def readback(img, out):
    from fatread import Fat
    raw = open(img, "rb").read()
    fat = Fat(raw[2048 * 512:])
    exp = os.path.join(out, "exp")
    for name in sorted(os.listdir(exp)):
        want = open(os.path.join(exp, name), "rb").read()
        e = fat.find(name)
        got = fat.read(e) if e else None
        check(got == want, "%s on the card equals what it must hold (%s bytes, wanted %d)" % (name, None if got is None else len(got), len(want)))


if __name__ == "__main__":
    if sys.argv[1] == "run":
        try:
            run(int(sys.argv[2]), sys.argv[3])
        except Exception as e:      # a client error is a failure, with the line it came from
            import traceback
            traceback.print_exc()
            check(False, "the client stopped: %r" % e)
    else:
        readback(sys.argv[2], sys.argv[3])
    print("%s" % ("PASS emu_t367" if not fails else "FAIL emu_t367: %d" % fails))
    sys.exit(1 if fails else 0)
