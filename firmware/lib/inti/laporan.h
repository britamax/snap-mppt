// Isi web dan Home Assistant: riwayat 48 jam, JSON, dan pesan pengenalan MQTT. Murni, bisa diuji di PC.
#pragma once
#include <stdint.h>
#include <stddef.h>

struct Cuplik { uint32_t t; int16_t p, ib, suhu; uint16_t vb, vp, pwm; };   // t = detik sejak menyala (akhir selang); p 0,1 W; ib 10 mA; suhu 0,1 C; vb mV; vp 0,1 V; pwm 0,1 %
constexpr int16_t SUHU_KOSONG = INT16_MIN;

class Riwayat {                              // rata-rata 5 menit. Alat tidak punya jam: browser yang mencocokkan ke waktu setempat.
public:
    static constexpr int N = 576, SELANG = 300;
    void tambah(uint32_t detik, float vb, float ib, float vp, float pwm, float suhu, bool suhuOk);
    int jumlah() const { return n; }
    const Cuplik &ke(int i) const { return d[(w + N - n + i) % N]; }        // 0 = tertua
private:
    void tutup();
    Cuplik d[N]; int n = 0, w = 0;
    uint32_t slot = 0; int nJ = 0, nS = 0; double jp = 0, jv = 0, ji = 0, jpv = 0, jd = 0, js = 0;
};
size_t tulisCuplik(char *b, size_t n, const Cuplik &c);

struct Laporan {
    float vbat = 0, ibat = 0, vpv = 0, suhu = 0, target = 0, lebih = 0, iMaks = 0, kalV = 1, kalI = 1, kalNol = 0, kalPv = 1;
    double ahIsi = 0, ahPakai = 0, whIsi = 0, whPakai = 0;
    bool suhuOk = false, sensor = false, pvOn = false, kipas = false, isi = false, sapu = false, kunci = false, ha = false;
    uint16_t duty = 0, akhirSD = 0, port = 0; uint8_t sistem = 0; int rssi = 0, reset = 0;
    uint32_t siklus = 0, jeda = 0, nyala = 0, memori = 0;
    const char *versi = "", *status = "", *tahap = "", *sebab = "", *jenis = "", *layar = "", *layarPilih = "";
    const char *jar = "", *jarSt = "", *ssid = "", *apnama = "", *ip = "", *haSt = "", *host = "", *pengguna = "";
    const char *log[10] = {}; uint32_t logT[10] = {}; int nLog = 0;
};
// Semua mengembalikan panjang tulisan, atau 0 bila tidak muat.
size_t tulisWeb(char *b, size_t n, const Laporan &l);
size_t tulisHa(char *b, size_t n, const Laporan &l);
int    jumlahHa();
size_t tulisKenalHa(char *topik, size_t nt, char *b, size_t n, int ke, const char *id, const char *versi);
