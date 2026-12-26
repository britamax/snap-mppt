# Menyatukan web/sumber menjadi src/halaman.h (gzip). Jalan otomatis tiap build, atau: python gabung.py
import re, io, gzip, os
try:
    Import("env"); AKAR = env["PROJECT_DIR"]
except NameError:
    AKAR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
SUMBER, TUJUAN = os.path.join(AKAR, "web", "sumber"), os.path.join(AKAR, "src", "halaman.h")
baca = lambda n: io.open(os.path.join(SUMBER, n), encoding="utf-8").read()
s = baca("halaman.html").replace("{{{halaman.js}}", "{\n" + baca("halaman.js"))
s = re.sub(r"\{\{([\w.]+)\}\}", lambda m: baca(m[1]).strip(), s)
z = gzip.compress(s.encode("utf-8"), 9, mtime=0)
isi = "// Dibuat oleh web/sumber/gabung.py. Jangan disunting.\n#pragma once\n#include <stdint.h>\nstatic const uint8_t HALAMAN[] = {\n"
isi += "\n".join(",".join(map(str, z[i:i + 32])) + "," for i in range(0, len(z), 32)) + "\n};\n"
if not os.path.exists(TUJUAN) or io.open(TUJUAN, encoding="utf-8").read() != isi:
    io.open(TUJUAN, "w", encoding="utf-8", newline="\n").write(isi)
print("halaman web: %d byte, gzip %d" % (len(s.encode("utf-8")), len(z)))
