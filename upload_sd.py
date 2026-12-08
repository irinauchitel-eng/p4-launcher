# Copy the SDcard folder to the board's SD card over USB (COM4) with mpremote
import os, sys, subprocess

HERE = os.path.dirname(os.path.abspath(__file__))
LIB = os.path.join(HERE, "_esptool")
PORT = "COM4"
env = dict(os.environ, PYTHONPATH=LIB)

if subprocess.run([sys.executable, "-c", "import mpremote"], env=env).returncode:
    print("Installing mpremote ...")
    subprocess.check_call([sys.executable, "-m", "pip", "install", "--upgrade", "--target", LIB, "mpremote"])

def mp(*args):
    cmd = [sys.executable, "-m", "mpremote", "connect", PORT, "resume"] + list(args)
    print(">", " ".join(args))
    r = subprocess.run(cmd, env=env, capture_output=True, text=True, encoding="utf-8", errors="replace")
    print(r.stdout.strip(), r.stderr.strip())
    return r.returncode

mp("exec", "import os; print('SD:', os.listdir('/sd'))")
src = os.path.join(HERE, "SDcard")
for root, dirs, files in os.walk(src):
    rel = os.path.relpath(root, src).replace("\\", "/")
    dst = "/sd" if rel == "." else "/sd/" + rel
    if rel != ".":
        mp("exec", "import os\ntry:\n os.mkdir('%s')\nexcept OSError:\n pass" % dst)
    for f in files:
        mp("fs", "cp", os.path.join(root, f), ":" + dst + "/" + f)
mp("exec", "import os; print('launcher:', os.listdir('/sd/launcher')); print('update:', os.listdir('/sd/update')); print(os.stat('/sd/launcher/background.png'))")
print("DONE")
