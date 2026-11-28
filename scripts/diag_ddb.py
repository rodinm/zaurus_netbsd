#!/usr/bin/env python3
"""scripts/diag_ddb.py — catch a stalled QEMU boot and dump kernel state from DDB.

Boots a serial-console kernel with the console on a mux unix socket. If the
serial output stops changing for STALL seconds before the shell prompt, sends
BREAK (C-a b) to enter DDB and runs the given commands. Repeats boots until a
stall is caught (or --attempts runs out). Output: build/diag/ddb/console.log

Usage: scripts/diag_ddb.py [--kernel PATH] [--attempts N] [--stall SEC] [ddb commands...]
       scripts/diag_ddb.py --now 15 ps        # break in after 15 s regardless of stall
"""
import argparse, os, socket, subprocess, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "build/diag/ddb")
SOCK = os.path.join(OUT, "con.sock")

ap = argparse.ArgumentParser()
ap.add_argument("--kernel", default=os.path.join(ROOT, "build/kernels/netbsd-ZAURUS_QEMU"))
ap.add_argument("--attempts", type=int, default=10)
ap.add_argument("--stall", type=float, default=10)
ap.add_argument("--now", type=float, help="break in after this many seconds, no stall detection")
ap.add_argument("cmds", nargs="*", default=["ps/l", "show all tstiles", "trace/t 0.2"])
args = ap.parse_args()

os.makedirs(OUT, exist_ok=True)
log = open(os.path.join(OUT, "console.log"), "wb")


def boot():
    if os.path.exists(SOCK):
        os.unlink(SOCK)
    q = subprocess.Popen([
        f"{ROOT}/tools/qemu-8.2.2/build/qemu-system-arm", "-M", "spitz", "-m", "64M",
        "-display", "none", "-audiodev", f"wav,id=snd0,path={OUT}/audio.wav", "-machine", "audiodev=snd0",
        "-chardev", f"socket,id=s0,path={SOCK},server=on,wait=on,mux=on",
        "-serial", "chardev:s0", "-mon", "chardev=s0,mode=readline",
        "-kernel", args.kernel,
        "-drive", f"file={ROOT}/images/zaurus_cf.img,if=ide,format=raw,snapshot=on,file.locking=off",
        "-drive", f"file={ROOT}/images/zaurus_sd.img,if=sd,format=raw,snapshot=on,file.locking=off",
    ], stdout=subprocess.DEVNULL, stderr=subprocess.STDOUT)
    for _ in range(50):
        if os.path.exists(SOCK):
            break
        time.sleep(0.1)
    s = socket.socket(socket.AF_UNIX)
    s.connect(SOCK)
    s.settimeout(0.2)
    return q, s


def drain(s, sec, buf):
    end = time.time() + sec
    while time.time() < end:
        try:
            d = s.recv(65536)
            if d:
                buf.extend(d)
                log.write(d); log.flush()
        except socket.timeout:
            pass


def send(s, text, buf, pause=3.0):
    for ch in text.encode():          # slow typing: the PXA UART FIFO is small
        s.send(bytes([ch])); time.sleep(0.02)
    drain(s, pause, buf)


for attempt in range(1, args.attempts + 1):
    log.write(f"\n=== boot attempt {attempt} ===\n".encode())
    q, s = boot()
    buf = bytearray()
    caught = False
    if args.now:
        drain(s, args.now, buf)
        caught = True
    else:
        last_len, last_change, start = 0, time.time(), time.time()
        while time.time() - start < 120:
            drain(s, 0.5, buf)
            if b"zaurus-c860#" in buf:
                break
            if len(buf) != last_len:
                last_len, last_change = len(buf), time.time()
            elif time.time() - last_change > args.stall:
                caught = True
                break
    if caught:
        tail = bytes(buf).splitlines()[-1:] or [b""]
        print(f"attempt {attempt}: stalled after {tail[0].decode(errors='replace')!r}, entering DDB")
        log.write(b"\n=== sending BREAK ===\n")
        s.send(b"\x01b")
        drain(s, 2, buf)
        for c in args.cmds:
            log.write(f"\n=== {c} ===\n".encode())
            send(s, c + "\r", buf)
    else:
        print(f"attempt {attempt}: booted normally")
    s.send(b"\x01c"); time.sleep(0.3); s.send(b"quit\n")
    time.sleep(1)
    q.kill()
    if caught:
        break

log.close()
print(f"log: {os.path.join(OUT, 'console.log')}")
