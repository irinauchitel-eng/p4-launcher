# Flash the P4 Launcher 0.33.3 (Irina) to the ESP32-P4 on COM4
# Uses a recent esptool (v5+), installed into a local "_esptool" folder,
# because the esptool bundled with Thonny (4.8) does not handle the ESP32-P4 v3.
import os, sys, subprocess

HERE = os.path.dirname(os.path.abspath(__file__))
fw = os.path.join(HERE, "firmware", "launcher_guition_p4_43_v3_0.33.3_full.bin")
PORT = "COM4"
LIB = os.path.join(HERE, "_esptool")

env = dict(os.environ, PYTHONPATH=LIB)
ok = subprocess.run([sys.executable, "-c", "import esptool,sys; sys.exit(int(esptool.__version__.split('.')[0])<5)"],
                    env=env).returncode == 0
if not ok:
    print("Installing esptool 5 ...")
    subprocess.check_call([sys.executable, "-m", "pip", "install", "--upgrade",
                           "--target", LIB, "esptool>=5"])

print("firmware:", fw, os.path.getsize(fw), "bytes")
r = subprocess.run([sys.executable, "-m", "esptool", "--chip", "esp32p4", "--port", PORT,
                    "--baud", "460800", "--before", "default-reset", "--after", "hard-reset",
                    "write-flash", "0x0", fw], env=env)
print("DONE" if r.returncode == 0 else "FAILED (code %d)" % r.returncode)
