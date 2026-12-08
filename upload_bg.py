# Copy SDcard/launcher/background.png to /sd/launcher/background.png on the board (COM4)
# using the MicroPython raw REPL in small base64 chunks.
import os, time, base64, hashlib, serial

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "SDcard", "launcher", "background.png")
DST = "/sd/launcher/background.png"
data = open(SRC, "rb").read()

s = serial.Serial("COM4", 115200, timeout=1)
s.dtr = False; s.rts = False

def read_until(token, timeout=10):
    buf = b""; end = time.time() + timeout
    while time.time() < end:
        buf += s.read(s.in_waiting or 1)
        if buf.endswith(token):
            return buf
    raise RuntimeError("timeout, got: %r" % buf[-200:])

def slow_write(b):
    for i in range(0, len(b), 128):
        s.write(b[i:i+128]); s.flush(); time.sleep(0.004)

def run(code, timeout=10):
    slow_write(code.encode())
    s.write(b"\x04")
    r = read_until(b"\x04>", timeout)
    out, err = r[2:].split(b"\x04")[0], r.split(b"\x04")[1]
    if err.strip():
        raise RuntimeError(err.decode(errors="replace"))
    return out.decode(errors="replace")

# opening the port may reboot the board: wait for its prompt
try:
    read_until(b">>> ", 15)
except RuntimeError:
    pass
for attempt in range(5):
    s.write(b"\r\x03\x03"); time.sleep(0.5); s.reset_input_buffer()
    s.write(b"\x01")
    try:
        read_until(b"raw REPL; CTRL-B to exit\r\n>", 3); break
    except RuntimeError:
        time.sleep(1)
else:
    raise SystemExit("could not enter raw REPL")
print(run("import os, binascii\nprint(os.listdir('/sd/launcher'))"))
run("f=open('/sd/launcher/bg.tmp','wb')")
CH = 2048
for i in range(0, len(data), CH):
    b64 = base64.b64encode(data[i:i+CH]).decode()
    run("f.write(binascii.a2b_base64('%s'))" % b64)
    if (i // CH) % 10 == 0:
        print("%3d%%" % (100 * i // len(data)))
run("f.close()")
out = run("s=0\nn=0\nf=open('/sd/launcher/bg.tmp','rb')\nwhile True:\n b=f.read(4096)\n if not b: break\n n+=len(b)\n for x in b: s=(s*31+x)&0xffffffff\nf.close()\nprint(s, n)", 120)
dev_hash, dev_size = out.split()
h = 0
for x in data:
    h = (h * 31 + x) & 0xffffffff
pc_hash = str(h)
print("board:", dev_hash, dev_size)
print("pc:   ", pc_hash, len(data))
if dev_hash == pc_hash and int(dev_size) == len(data):
    run("try:\n os.rename('%s','/sd/launcher/background_old.png')\nexcept OSError:\n pass\nos.rename('/sd/launcher/bg.tmp','%s')" % (DST, DST))
    print(run("print(os.listdir('/sd/launcher'), os.stat('%s')[6])" % DST))
    print("DONE - background copied and verified")
else:
    print("FAILED - hash mismatch, old background kept")
s.write(b"\x02")  # back to normal REPL
s.close()
