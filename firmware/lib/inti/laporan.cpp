#include "laporan.h"
#include <math.h>
#include <stdio.h>
#include <stdarg.h>

static double jepitD(double x, double a, double z) { return x < a ? a : x > z ? z : x; }
void Riwayat::tutup() {
    if (nJ) {
        Cuplik &c = d[w]; double k = 1.0 / nJ;
        c.t = (slot + 1) * SELANG; c.p = (int16_t)lround(jepitD(jp * k * 10, -32000, 32000)); c.ib = (int16_t)lround(jepitD(ji * k * 100, -32000, 32000));
        c.vb = (uint16_t)lround(jepitD(jv * k * 1000, 0, 65000)); c.vp = (uint16_t)lround(jepitD(jpv * k * 10, 0, 65000)); c.pwm = (uint16_t)lround(jepitD(jd * k * 10, 0, 1000));
        c.suhu = nS ? (int16_t)lround(js / nS * 10) : SUHU_KOSONG;
        w = (w + 1) % N; if (n < N) n++;
    }
    nJ = nS = 0; jp = jv = ji = jpv = jd = js = 0;
}
void Riwayat::tambah(uint32_t detik, float vb, float ib, float vp, float pwm, float suhu, bool suhuOk) {
    if (detik / SELANG != slot) { tutup(); slot = detik / SELANG; }
    nJ++; jp += (double)vb * ib; jv += vb; ji += ib; jpv += vp; jd += pwm; if (suhuOk) { js += suhu; nS++; }
}
size_t tulisCuplik(char *b, size_t n, const Cuplik &c) {
    char s[10] = ""; if (c.suhu != SUHU_KOSONG) snprintf(s, sizeof s, "%.1f", c.suhu / 10.0);
    int k = snprintf(b, n, "%u;%.1f;%.3f;%.2f;%.1f;%.1f;%s\n", (unsigned)c.t, c.p / 10.0, c.vb / 1000.0, c.ib / 100.0, c.vp / 10.0, c.pwm / 10.0, s);
    return k > 0 && (size_t)k < n ? k : 0;
}

namespace {
struct Tulis {                               // penyusun JSON kecil
    char *b; size_t n, k = 0; bool penuh = false, koma = false;
    Tulis(char *b_, size_t n_) : b(b_), n(n_) { mentah("{"); }
    void mentah(const char *f, ...) {
        if (penuh) return;
        va_list a; va_start(a, f); int r = vsnprintf(b + k, n - k, f, a); va_end(a);
        if (r < 0 || (size_t)r >= n - k) penuh = true; else k += r;
    }
    void kunci(const char *s) { mentah(koma ? ",\"%s\":" : "\"%s\":", s); koma = true; }
    void isiTeks(const char *s) {
        mentah("\"");
        for (; *s; s++) { unsigned char c = *s; if (c == '"' || c == '\\') mentah("\\%c", c); else if (c < 32) mentah("\\u%04x", c); else mentah("%c", c); }
        mentah("\"");
    }
    void teks(const char *kk, const char *s) { kunci(kk); isiTeks(s); }
    void angka(const char *kk, double x, int des) { kunci(kk); if (isfinite(x)) mentah("%.*f", des, x); else mentah("null"); }
    void bulat(const char *kk, long x) { kunci(kk); mentah("%ld", x); }
    size_t tutup() { mentah("}"); return penuh ? 0 : k; }
};
struct Butir { const char *kunci, *nama, *satuan, *kelas, *sifat; };   // satuan nullptr = teks; kelas "biner" = ya/tidak
const Butir BUTIR[] = {
    {"vbat", "Tegangan baterai", "V", "voltage", "measurement"}, {"ibat", "Arus baterai", "A", "current", "measurement"},
    {"daya", "Daya", "W", "power", "measurement"}, {"wh_isi", "Energi terisi", "Wh", "energy", "total_increasing"},
    {"wh_pakai", "Energi terpakai", "Wh", "energy", "total_increasing"}, {"ah_isi", "Ah terisi", "Ah", "", "total_increasing"},
    {"vpv", "Tegangan panel", "V", "voltage", "measurement"}, {"pwm", "Posisi PWM", "%", "", "measurement"},
    {"sd", "Akhir SD", "%", "", "measurement"}, {"target", "Target tegangan", "V", "voltage", "measurement"},
    {"status", "Status", nullptr, "", ""}, {"tahap", "Tahap", nullptr, "", ""}, {"gangguan", "Gangguan", nullptr, "", ""},
    {"pvon", "PV_ON", nullptr, "biner", ""}, {"suhu", "Suhu MOSFET", "\xC2\xB0""C", "temperature", "measurement"}, {"kipas", "Kipas", nullptr, "biner", ""},
    {"siklus", "Siklus maks", "\xC2\xB5s", "", "measurement"}, {"rssi", "Sinyal WiFi", "dBm", "signal_strength", "measurement"},
};
}

size_t tulisWeb(char *b, size_t n, const Laporan &l) {
    Tulis t(b, n);
    t.angka("vbat", l.vbat, 3); t.angka("ibat", l.ibat, 3); t.angka("vpv", l.vpv, 2); t.angka("suhu", l.suhuOk ? l.suhu : NAN, 1);
    t.bulat("duty", l.duty); t.bulat("sd", l.akhirSD); t.angka("target", l.target, 2); t.angka("lebih", l.lebih, 2);
    t.teks("st", l.status); t.teks("th", l.tahap); t.teks("sb", l.sebab); t.bulat("pvOn", l.pvOn); t.bulat("sapu", l.sapu); t.bulat("sensor", l.sensor); t.bulat("kipas", l.kipas);
    t.angka("ahIsi", l.ahIsi, 3); t.angka("ahPakai", l.ahPakai, 3); t.angka("whIsi", l.whIsi, 1); t.angka("whPakai", l.whPakai, 1);
    t.bulat("aki", l.sistem); t.teks("jenis", l.jenis); t.angka("arus", l.iMaks, 0); t.bulat("isi", l.isi); t.teks("layar", l.layarPilih); t.teks("layarNama", l.layar);
    t.angka("kalV", l.kalV, 4); t.angka("kalI", l.kalI, 4); t.angka("kalNol", l.kalNol, 4); t.angka("kalPv", l.kalPv, 4);
    t.bulat("siklus", l.siklus); t.bulat("jeda", l.jeda); t.bulat("nyala", l.nyala); t.bulat("memori", l.memori); t.bulat("reset", l.reset); t.bulat("rssi", l.rssi);
    t.teks("versi", l.versi); t.teks("jar", l.jar); t.teks("jarSt", l.jarSt); t.teks("ssid", l.ssid); t.teks("apnama", l.apnama); t.teks("ip", l.ip); t.bulat("kunci", l.kunci);
    t.bulat("ha", l.ha); t.teks("haSt", l.haSt); t.teks("host", l.host); t.bulat("port", l.port); t.teks("pengguna", l.pengguna);
    t.kunci("log"); t.mentah("[");
    for (int i = 0; i < l.nLog; i++) { t.mentah(i ? ",[%u," : "[%u,", (unsigned)l.logT[i]); t.isiTeks(l.log[i]); t.mentah("]"); }
    t.mentah("]");
    return t.tutup();
}
size_t tulisHa(char *b, size_t n, const Laporan &l) {
    Tulis t(b, n);
    t.angka("vbat", l.vbat, 2); t.angka("ibat", l.ibat, 2); t.angka("daya", (double)l.vbat * l.ibat, 1); t.angka("wh_isi", l.whIsi, 1); t.angka("wh_pakai", l.whPakai, 1); t.angka("ah_isi", l.ahIsi, 2);
    t.angka("vpv", l.vpv, 1); t.angka("pwm", l.duty / 20.48, 1); t.angka("sd", l.akhirSD / 20.48, 1); t.angka("target", l.target, 2);
    t.teks("status", l.status); t.teks("tahap", l.tahap); t.teks("gangguan", l.sebab); t.bulat("pvon", l.pvOn); t.angka("suhu", l.suhuOk ? l.suhu : NAN, 1);
    t.bulat("kipas", l.kipas); t.bulat("siklus", l.siklus); t.bulat("rssi", l.rssi);
    return t.tutup();
}
int jumlahHa() { return sizeof BUTIR / sizeof BUTIR[0]; }
size_t tulisKenalHa(char *topik, size_t nt, char *b, size_t n, int ke, const char *id, const char *versi) {
    const Butir &u = BUTIR[ke]; bool biner = u.kelas[0] == 'b'; char s[80];
    int r = snprintf(topik, nt, "homeassistant/%s/mppt_%s/%s/config", biner ? "binary_sensor" : "sensor", id, u.kunci); if (r < 0 || (size_t)r >= nt) return 0;
    Tulis t(b, n); t.teks("name", u.nama);
    snprintf(s, sizeof s, "mppt_%s_%s", id, u.kunci); t.teks("unique_id", s);
    snprintf(s, sizeof s, "mppt/%s/data", id); t.teks("state_topic", s);
    snprintf(s, sizeof s, "{{ value_json.%s }}", u.kunci); t.teks("value_template", s);
    snprintf(s, sizeof s, "mppt/%s/ada", id); t.teks("availability_topic", s); t.bulat("expire_after", 60);
    if (biner) { t.teks("payload_on", "1"); t.teks("payload_off", "0"); }
    else { if (u.satuan) t.teks("unit_of_measurement", u.satuan); if (*u.kelas) t.teks("device_class", u.kelas); if (*u.sifat) t.teks("state_class", u.sifat); }
    t.kunci("device"); t.mentah("{\"identifiers\":[\"mppt_%s\"],\"name\":\"MPPT 2 PCB\",\"model\":\"MPPT 2 PCB\",\"sw_version\":\"%s\"}", id, versi);
    return t.tutup();
}
