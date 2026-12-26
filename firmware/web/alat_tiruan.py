# Alat tiruan untuk mencoba halaman web tanpa ESP32: python web/alat_tiruan.py [port] [sandi]
# Halaman yang disajikan sama persis dengan yang masuk firmware (src/halaman.h). Angkanya karangan.
import sys, re, json, math, random, time, threading, urllib.parse, os
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
AKAR = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HAL = lambda: bytes(map(int, re.findall(r"\d+", open(os.path.join(AKAR, "src", "halaman.h"), encoding="utf-8").read().split("= {")[1])))
T0 = time.time() - 40 * 3600
S = dict(vbat=13.6, ibat=9.1, vpv=34.6, suhu=47.0, duty=818, sd=2048, target=14.2, lebih=14.8, st="ISI", th="BULK", sb="-", pvOn=1, sapu=0, sensor=1, kipas=1, ahIsi=61.2, ahPakai=0.4, whIsi=826.0, whPakai=5.0,
  aki=12, jenis="lfp", arus=10, isi=1, layar="auto", layarNama="SH1106", kalV=1.0, kalI=1.0, kalNol=0.0, kalPv=1.0, siklus=0, jeda=0, nyala=0, memori=180000, reset=1, rssi=-58, versi="tiruan",
  jar="router", jarSt="router", ssid="WiFi Rumah", apnama="MPPT-2PCB", ip="127.0.0.1", kunci=0, ha=1, haSt="sambung", host="homeassistant.local", port=1883, pengguna="mppt", log=[])
SANDI = sys.argv[2] if len(sys.argv) > 2 else ""; S["kunci"] = int(bool(SANDI)); tunggu = 0
def catat(s): S["log"].insert(0, [int(time.time() - T0), s]); del S["log"][10:]
catat("Alat menyala (reset 1)"); catat("Tersambung ke router")
def detak():
    global tunggu
    while True:
        k, l = S["aki"] / 12, S["jenis"] == "lfp"; S["target"], S["lebih"] = (14.2 if l else 14.4) * k, (14.8 if l else 15.2) * k
        if not S["isi"]: S["st"] = "METER"
        elif not (10 * k < S["vbat"] < S["lebih"]): S["st"] = "TUNGGU"; tunggu = 0
        elif S["st"] != "ISI":
            S["st"] = "TUNGGU"; tunggu += 1
            if tunggu > 3: S["st"] = "ISI"; tunggu = 0; catat("Mengisi, tahap BULK")
        on = S["st"] == "ISI"; n = lambda x: random.uniform(-x, x)
        S["ibat"] = min(S["arus"], max(.2, S["ibat"] + (9.15 - S["ibat"]) * .45 + n(.1))) if on else 0.0
        S["vbat"] = 13.36 + .028 * S["ibat"] + n(.004); S["vpv"] = 34.4 + n(.3) if on else 41.3 + n(.1)
        S["duty"] = round((S["vbat"] / S["vpv"] + .006) * 2048) if on else 0; S["sd"] = 0 if not on else 2048 if S["ibat"] > 2 else round(S["duty"] * 1.8); S["pvOn"] = int(on and S["ibat"] > 1)
        S["nyala"] = int(time.time() - T0); time.sleep(1)
def riwayat():
    b = []
    for t in range(300, S["nyala"] // 300 * 300 + 1, 300):
        w = time.localtime(T0 + t - 150); j = w.tm_hour + w.tm_min / 60; m = max(0, math.sin((j - 5.8) / 12.1 * math.pi)) if 5.8 < j < 17.9 else 0
        ib = min(10, 10.6 * m * (1 - .4 * abs(math.sin(t / 5000)))) if m > .04 else 0; vb = 13.2 + .5 * m + .02 * ib; vp = 35 if ib else .2
        b.append("%d;%.1f;%.3f;%.2f;%.1f;%.1f;%s" % (t, vb * ib, vb, ib, vp, vb / vp * 100 if ib else 0, "%.1f" % (28 + 2 * ib)))
    return "\n".join(b) + "\n"
class W(BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def jawab(self, k, isi, jenis="text/plain", **h):
        isi = isi.encode() if isinstance(isi, str) else isi; self.send_response(k); self.send_header("Content-Type", jenis); self.send_header("Content-Length", str(len(isi)))
        for a, b in h.items(): self.send_header(a.replace("_", "-"), b)
        self.end_headers(); self.wfile.write(isi)
    def do_GET(self):
        if self.path == "/": self.jawab(200, HAL(), "text/html; charset=utf-8", Content_Encoding="gzip")
        elif self.path == "/api/data": self.jawab(200, json.dumps(S), "application/json")
        elif self.path == "/api/riwayat": self.jawab(200, riwayat())
        else: self.jawab(404, "tidak ada")
    def do_POST(self):
        global SANDI
        isi = self.rfile.read(int(self.headers.get("Content-Length", 0))).decode()
        if self.headers.get("X-Sandi") is None: return self.jawab(403, "DITOLAK: buka lewat halaman alat")
        if SANDI and self.headers["X-Sandi"] != SANDI: return self.jawab(401, "DITOLAK: sandi salah")
        if self.path == "/api/perintah":
            c, _, a = isi.partition(" "); ok = True
            if c == "isi": S["isi"] = int(a)
            elif c == "aki": S["aki"] = int(a); S["isi"] = 0
            elif c == "jenis": S["jenis"] = a; S["isi"] = 0
            elif c == "arus": S["arus"] = int(a)
            elif c == "layar": S["layar"] = a
            elif c in ("buka", "nolenergi"): pass
            elif c.startswith("kal") or c == "nol": ok = not S["isi"]
            else: ok = False
            if ok: catat("Web: " + isi)
            return self.jawab(200 if ok else 400, "OK" if ok else "DITOLAK: matikan pengisian dulu")
        f = dict(urllib.parse.parse_qsl(isi, keep_blank_values=True))
        if self.path == "/api/jaringan":
            if f.get("sandi") and len(f["sandi"]) < 8: return self.jawab(400, "DITOLAK: periksa nama WiFi, sandi WiFi minimal 8 huruf")
            pindah = f["jar"] != S["jar"] or f["ssid"] != S["ssid"]; S.update(jar=f["jar"], jarSt=f["jar"], ssid=f["ssid"], apnama=f["apnama"] or S["apnama"])
            if f.get("kunci"): SANDI = f["kunci"]; S["kunci"] = 1
            return self.jawab(200, "OK pindah" if pindah else "OK")
        S.update(ha=int(f["ha"]), haSt="sambung" if f["ha"] == "1" else "mati", host=f["host"], port=int(f["port"]), pengguna=f["pengguna"]); self.jawab(200, "OK")
if __name__ == "__main__":
    threading.Thread(target=detak, daemon=True).start(); P = int(sys.argv[1]) if len(sys.argv) > 1 else 8099
    print("buka http://localhost:%d" % P, flush=True); ThreadingHTTPServer(("127.0.0.1", P), W).serve_forever()
