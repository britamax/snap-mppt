// Simulasi: panel -> elko 1000uF -> buck sinkron (dihitung tiap siklus PWM, termasuk jeda IR2104 dan dioda badan) -> elko 1000uF -> baterai.
#include <unity.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <initializer_list>
#include "inti.h"

struct Alat {
    // panel (model eksponensial)
    double voc = 40, isc = 9, sinar = 1; bool panelAda = true;
    // baterai
    double ocv = 13.0, rb = 0.03; bool bat = true; double beban = 0;
    double galatPv = 1.0, derau = 0, L = 60e-6, CI = 1000e-6, teduh = 1, sdNaik = 0, sdTurun = 0;   // sdNaik/sdTurun: tepi SD terlambat (1k + kapasitansi D105); teduh: sinar pada separuh panel (dioda bypass)
    double vin = 0, il = 0, vo = 0, vAlarm = 1e9, vMis = 0, iMis = 0;
    double ilMin = 99, eDioda = 0, tNyala = 0;                  // arus induktor terdalam, energi hilang di dioda badan bawah
    bool alarmHW = false; double iMaks = -99, iMin = 99, voMaks = 0, vinMaks = 0;
    double sumP = 0; long nP = 0;
    static constexpr double CO = 1000e-6, RL = 0.02;
    double ipv(double v) const {
        if (!panelAda || sinar <= 0) return 0;
        double a = voc / 18.0, i = isc * sinar * teduh - isc * exp((v - voc) / a);
        if (teduh < 1) i = fmax(i, isc * sinar - isc * exp((v - voc / 2) / (a / 2)));   // hanya separuh terang yang bekerja
        return i > 0 ? i : 0;                                   // Q3/dioda menahan arus balik
    }
    double pmpp() const { double p = 0; for (double v = 0; v < voc; v += voc / 2000) p = fmax(p, v * ipv(v)); return p; }
    void siap() { vin = voc; vo = bat ? ocv : 0; vMis = vo; }
    double iBat() const { return bat ? (vo - ocv) / rb : 0; }
    // Satu potong siklus: tegangan simpul sakelar tetap. dioda: arus berhenti di nol.
    void potong(double t, double vsw, bool dioda, double &qi, double &qo, bool keVin) {
        if (t <= 0) return;
        double a = (vsw - vo - il * RL) / L, i2 = il + a * t, tt = t;
        if (dioda && il * i2 <= 0) { tt = a != 0 ? fmin(t, fmax(0, -il / a)) : 0; i2 = 0; }
        double q = (il + i2) / 2 * tt; qo += q; if (keVin) qi += q;
        if (vsw < 0) eDioda += 0.8 * q;
        il = i2; ilMin = fmin(ilMin, il);
    }
    void lepas(double t, double &qi, double &qo) { if (il > 0) potong(t, -0.8, true, qi, qo, false); else if (il < 0) potong(t, vin + 0.8, true, qi, qo, true); }
    void maju(const Keluaran &k, double t) {
        const double T = 1.0 / 39000, ton = 680e-9, toff = 150e-9;
#ifdef LAMA
        const int akhir = 2048;
#else
        const int akhir = k.akhirSD;
#endif
        for (int n = (int)lround(t / T); n > 0; n--) {
            bool on = k.sd && !alarmHW; double qi = 0, qo = 0;
            if (on) {
                double hs = k.duty / 2048.0 * T, ls = akhir / 2048.0 * T;
                bool penuh = akhir >= 2048 || T - ls < sdTurun;                             // SD tidak sempat turun
                double a = fmin(hs, ls) + toff - ton - (penuh ? 0 : sdNaik); if (a < 0) a = 0; // MOSFET atas
                double jeda = ton - toff, b = penuh ? T - a - 2 * jeda : fmin(ls + sdTurun - hs - jeda, T - a - 2 * jeda); if (b < 0) b = 0;
                potong(a, vin, false, qi, qo, true); lepas(jeda, qi, qo);
                potong(b, 0, false, qi, qo, false); lepas(T - a - jeda - b, qi, qo);
                tNyala += T;
            } else lepas(T, qi, qo);
            vin += (ipv(vin) * T - qi - 0.0001 * vin * T) / CI;
            if (vin < vo - 0.7) vin = vo - 0.7;                 // dioda badan Q1
            double ir = qo / T;
            if (bat) { double g = T / (CO * rb); vo = (vo + T * (ir - beban) / CO + g * ocv) / (1 + g); }
            else vo = fmax(0, vo + T * (ir - 0.03) / CO);
            vMis += T * (vo - vMis) / 0.0008;                   // filter C4 + waktu konversi INA226
            iMis += T * (iBat() - iMis) / 0.0005;               // waktu konversi arus
            if (vMis > vAlarm) alarmHW = true;                  // ALE menarik SD lewat D5 (latch)
            if (on) { double ib = iBat(); iMaks = fmax(iMaks, ib); iMin = fmin(iMin, ib); }
            voMaks = fmax(voMaks, vo); vinMaks = fmax(vinMaks, vin);
        }
    }
    double acak() const { return derau * (2.0 * rand() / RAND_MAX - 1); }
};
struct Uji {
    Alat a; Pengisi p; Konfig k; float suhu = 40; bool suhuOk = true, sensorOk = true; Keluaran o{}; bool sdLama = false;
    void pasang(int sis, float i, Jenis j = Jenis::LFP) { k.sistem = sis; k.iMaks = i; k.jenis = j; k.isi = true; p.atur(k); a.vAlarm = batasUntuk(sis, j).lebih * 1.03; a.siap(); }
    void langkah() {
        Masukan m{(float)(a.vMis + a.acak() * 0.02), (float)(a.iMis + a.acak()), (float)(a.vin * a.galatPv), suhu, suhuOk, sensorOk, a.alarmHW};
        o = p.langkah(m);
        if (o.sd && !sdLama) a.alarmHW = false;                 // main.cpp membersihkan latch sebelum mulai
        sdLama = o.sd; a.maju(o, DT);
        if (o.sd) { a.sumP += a.vin * a.ipv(a.vin); a.nP++; }
    }
    void sinarKe(double s, double lama) { double s0 = a.sinar; for (double t = 0; t < lama; t += DT) { a.sinar = s0 + (s - s0) * t / lama; langkah(); } a.sinar = s; }
    void jalan(double t) { for (long n = lround(t / DT); n > 0; n--) langkah(); }
    void nolkan() { a.sumP = 0; a.nP = 0; a.iMaks = -99; a.iMin = 99; a.voMaks = 0; a.vinMaks = 0; a.ilMin = 99; a.eDioda = a.tNyala = 0; }
    double efisiensi() const { return a.nP ? a.sumP / a.nP / a.pmpp() : 0; }
};
void setUp() { srand(1); } void tearDown() {}

static void mppt(int sis, double ocv, double voc, double isc, double galat) {
    Uji u; u.a.ocv = ocv; u.a.voc = voc; u.a.isc = isc; u.a.galatPv = galat; u.a.derau = 0.03; u.pasang(sis, 30);
    u.jalan(12); TEST_ASSERT_EQUAL(Status::JALAN, u.p.status());
    double awalMin = u.a.iMin, awalMaks = u.a.iMaks; u.nolkan(); u.jalan(10);
    char s[120]; snprintf(s, sizeof s, "%dV Voc%.0f galat%.2f: MPPT %.2f%%, I %.1f A, mulai %.1f..%.1f A", sis, voc, galat, 100 * u.efisiensi(), u.a.iBat(), awalMin, awalMaks);
    TEST_MESSAGE(s); TEST_ASSERT_TRUE(u.efisiensi() > 0.97); TEST_ASSERT_TRUE(u.o.pvOn);
}
void t_mppt_12_22() { mppt(12, 12.8, 22, 9, 1.0); }
void t_mppt_12_40() { mppt(12, 12.8, 40, 9, 1.03); }
void t_mppt_12_90() { mppt(12, 12.8, 90, 3, 0.98); }
void t_mppt_24_45() { mppt(24, 26, 45, 10, 0.97); }
void t_mppt_48_90() { mppt(48, 52, 90, 10, 1.02); }
void t_mppt_12_22_galat() { mppt(12, 12.8, 22, 9, 0.93); }

void t_batas_arus() {
    Uji u; u.a.voc = 90; u.a.isc = 9; u.pasang(12, 10); u.jalan(15); double puncak = u.a.iMaks; u.nolkan(); u.jalan(5);
    char s[90]; snprintf(s, sizeof s, "puncak %.2f, tenang %.2f..%.2f A", puncak, u.a.iMin, u.a.iMaks); TEST_MESSAGE(s);
    TEST_ASSERT_EQUAL(Status::JALAN, u.p.status()); TEST_ASSERT_TRUE(puncak < 14.5); TEST_ASSERT_TRUE(u.a.iMaks < 12 && u.a.iMin > 7.5);
}
static void melonjak(double lama) {
    Uji u; u.a.voc = 45; u.a.isc = 12; u.a.sinar = 0.15; u.pasang(12, 10); u.jalan(8); u.nolkan();
    for (double t = 0; t < lama; t += DT) { u.a.sinar = 0.15 + 0.85 * t / lama; u.langkah(); }
    u.a.sinar = 1; u.jalan(14);
    char s[110]; snprintf(s, sizeof s, "sinar 15->100%% dalam %.1f s: puncak %.1f A, terdalam %.1f A, sebab %s, status %s", lama, u.a.iMaks, u.a.iMin, nama(u.p.sebab()), nama(u.p.status())); TEST_MESSAGE(s);
    TEST_ASSERT_EQUAL(Status::JALAN, u.p.status()); TEST_ASSERT_TRUE(u.a.iMin > -1);
    if (lama > 0.1) TEST_ASSERT_TRUE(u.a.iMaks < 14.5);
}
void t_sinar_awan() { melonjak(0.3); }
void t_sinar_seketika() { melonjak(0); }
void t_tegangan_tetap_lalu_float() {
    Uji u; u.a.ocv = 13.95; u.a.rb = 0.05; u.pasang(12, 10); u.jalan(12); u.nolkan(); u.jalan(3);
    char s[90]; snprintf(s, sizeof s, "CV %.3f V, maks %.3f, %.1f A, %s", u.a.vo, u.a.voMaks, u.a.iBat(), nama(u.p.tahap())); TEST_MESSAGE(s);
    TEST_ASSERT_EQUAL(Tahap::ABSORPSI, u.p.tahap()); TEST_ASSERT_TRUE(u.a.voMaks < 14.45); TEST_ASSERT_FLOAT_WITHIN(0.12, 14.2, u.a.vo);
    u.a.ocv = 14.185; u.jalan(110); TEST_ASSERT_EQUAL(Tahap::FLOAT, u.p.tahap());
    u.a.ocv = 12.6; u.jalan(100); TEST_ASSERT_EQUAL(Tahap::BULK, u.p.tahap()); TEST_ASSERT_EQUAL(Status::JALAN, u.p.status());
}
void t_malam() {
    Uji u; u.pasang(12, 10); u.jalan(8); u.nolkan(); u.a.sinar = 0; u.jalan(20);
    char s[90]; snprintf(s, sizeof s, "arus balik terdalam %.2f A, sebab %s", u.a.iMin, nama(u.p.sebab())); TEST_MESSAGE(s);
    TEST_ASSERT_FALSE(u.o.sd); TEST_ASSERT_FALSE(u.o.pvOn); TEST_ASSERT_TRUE(u.a.iMin > -6); u.jalan(60); TEST_ASSERT_FALSE(u.o.sd);
    TEST_ASSERT_TRUE(u.p.status() != Status::KUNCI);
    u.a.sinar = 1; u.a.vin = u.a.voc; u.jalan(20); TEST_ASSERT_EQUAL(Status::JALAN, u.p.status());
}
static void lepas(int sis, double ocv, double voc, float batasV) {
    Uji u; u.a.ocv = ocv; u.a.voc = voc; u.a.isc = 10; u.pasang(sis, 10); u.jalan(10); u.nolkan(); u.a.bat = false; u.jalan(6);
    char s[90]; snprintf(s, sizeof s, "%dV baterai lepas: puncak %.1f V, sebab %s", sis, u.a.voMaks, nama(u.p.sebab())); TEST_MESSAGE(s);
    TEST_ASSERT_FALSE(u.o.sd); TEST_ASSERT_TRUE(u.a.voMaks < batasV);
}
void t_lepas_12() { lepas(12, 13, 45, 35); }
void t_lepas_48() { lepas(48, 52, 90, 80); }
void t_kunci_setelah_berulang() {
    Uji u; u.pasang(12, 10); u.jalan(5);
    for (int i = 0; i < 5; i++) { u.jalan(20); u.sensorOk = false; u.jalan(0.01); u.sensorOk = true; }
    TEST_ASSERT_EQUAL(Status::KUNCI, u.p.status()); u.jalan(30); TEST_ASSERT_FALSE(u.o.sd);
    u.p.bukaKunci(); u.jalan(5); TEST_ASSERT_EQUAL(Status::JALAN, u.p.status());
}
void t_baterai_salah() {
    { Uji u; u.a.ocv = 26; u.pasang(12, 10); u.jalan(10); TEST_ASSERT_FALSE(u.o.sd); }
    { Uji u; u.a.ocv = 13; u.pasang(24, 10); u.jalan(10); TEST_ASSERT_FALSE(u.o.sd); }
    { Uji u; u.a.bat = false; u.pasang(12, 10); u.jalan(10); TEST_ASSERT_FALSE(u.o.sd); }
}
void t_alarm() {
    Uji u; u.pasang(12, 10); u.jalan(8); TEST_ASSERT_TRUE(u.o.sd); u.a.alarmHW = true; u.langkah();
    TEST_ASSERT_FALSE(u.o.sd); TEST_ASSERT_FALSE(u.o.pvOn); TEST_ASSERT_EQUAL(Sebab::ALARM_OV, u.p.sebab()); u.jalan(20); TEST_ASSERT_EQUAL(Status::JALAN, u.p.status());
    u.p.gagalMulai(Sebab::ALE_PUTUS); u.langkah(); TEST_ASSERT_FALSE(u.o.sd);
}
void t_belum_diatur() {
    Uji u; u.a.siap(); u.p.atur(Konfig()); u.jalan(10); TEST_ASSERT_EQUAL(Status::METER, u.p.status()); TEST_ASSERT_FALSE(u.o.sd);
    Konfig k; k.isi = true; k.sistem = 36; u.p.atur(k); u.jalan(10); TEST_ASSERT_FALSE(u.o.sd);
}
void t_panas() {
    Uji u; u.a.voc = 45; u.a.isc = 12; u.pasang(12, 10); u.jalan(8); u.suhu = 75; u.jalan(5); TEST_ASSERT_FLOAT_WITHIN(1.2, 5, u.a.iBat());
    u.suhu = 86; u.jalan(0.01); TEST_ASSERT_FALSE(u.o.sd); u.jalan(20); TEST_ASSERT_FALSE(u.o.sd);
    u.suhu = 50; u.suhuOk = false; u.jalan(15); TEST_ASSERT_TRUE(u.a.iBat() < 4);
}
// ---- MOSFET bawah mati lebih awal: arus induktor tidak boleh berbalik berarti, walau L dan bacaan panel meleset
static void redup(int sis, double ocv, double voc, double galat, double L) {
    Uji u; u.a.ocv = ocv; u.a.voc = voc; u.a.isc = 6; u.a.galatPv = galat; u.a.L = L; u.a.derau = 0.03; u.a.sdNaik = 0.5e-6; u.a.sdTurun = 0.25e-6; u.pasang(sis, 20); u.jalan(10); u.nolkan();
    double terdalam = 0, dioda = 0;
    for (double s = 1; s > 0.03; s *= 0.7) { u.sinarKe(s, 0.05); u.jalan(3); terdalam = fmin(terdalam, u.a.ilMin); dioda = fmax(dioda, u.a.tNyala > 0 ? u.a.eDioda / u.a.tNyala : 0); u.nolkan(); }
    char t[120]; snprintf(t, sizeof t, "%dV Voc%.0f galat%.2f L%.0fuH: arus induktor terdalam %.2f A, dioda badan maks %.1f W", sis, voc, galat, L * 1e6, terdalam, dioda);
    TEST_MESSAGE(t); TEST_ASSERT_TRUE(terdalam > -2.0); TEST_ASSERT_TRUE(dioda < 4);
}
static void redupSemua(int sis, double ocv, double voc) { for (double galat : {0.93, 1.0, 1.07}) for (double L : {42e-6, 60e-6, 75e-6}) redup(sis, ocv, voc, galat, L); }
void t_redup_12_22() { redupSemua(12, 12.8, 22); }
void t_redup_12_90() { redupSemua(12, 12.8, 90); }
void t_redup_48_90() { redupSemua(48, 52, 90); }
// Panel dicabut (nol detik) lebih cepat daripada langkah kendali 2 ms, jadi arus balik sesaat tidak terhindar; yang wajib: berhenti pada langkah berikutnya.
static void gelap(int sis, double ocv, double voc) {
    for (double lama : {0.0, 0.05}) { Uji u; u.a.ocv = ocv; u.a.voc = voc; u.a.isc = 9; u.a.galatPv = 1.07; u.pasang(sis, 30); u.jalan(10); u.nolkan();
        u.sinarKe(0, lama); if (lama == 0) u.jalan(0.004); double awal = u.a.ilMin, awalB = u.a.iMin; if (lama == 0) u.nolkan(); u.jalan(8);
        char s[130]; snprintf(s, sizeof s, "%dV gelap dalam %.0f ms: induktor %.2f A, baterai %.2f A, sesudahnya induktor %.2f A", sis, lama * 1000, awal, awalB, u.a.ilMin); TEST_MESSAGE(s);
        TEST_ASSERT_TRUE(awal > -7); TEST_ASSERT_TRUE(u.a.ilMin > -2); TEST_ASSERT_TRUE(u.a.iMin > -0.5); TEST_ASSERT_FALSE(u.o.sd); }
}
void t_gelap_mendadak() { gelap(12, 12.8, 40); gelap(48, 52, 90); }
// ---- sapuan berkala: separuh panel teduh setelah berjalan, P&O tertahan di puncak kecil, sapuan 30 menit menemukannya
void t_teduh_sapuan() {
    Uji u; u.a.voc = 80; u.a.isc = 8; u.a.derau = 0.03; u.pasang(12, 30); u.jalan(20);
    u.a.teduh = 0.35; u.jalan(10); u.nolkan(); u.jalan(5); double sebelum = u.efisiensi();
    u.jalan(1800); u.nolkan(); u.jalan(5); double sesudah = u.efisiensi();
    char s[110]; snprintf(s, sizeof s, "separuh panel teduh: daya %.0f%% sebelum sapuan, %.0f%% sesudah", 100 * sebelum, 100 * sesudah); TEST_MESSAGE(s);
    TEST_ASSERT_EQUAL(Status::JALAN, u.p.status()); TEST_ASSERT_TRUE(sebelum < 0.9); TEST_ASSERT_TRUE(sesudah > 0.97);
}
void t_teduh_sejak_awal() {
    for (int sis : {12, 24}) { Uji u; u.a.ocv = sis * 13 / 12.0; u.a.voc = 80; u.a.isc = 8; u.a.teduh = 0.35; u.pasang(sis, 30); u.jalan(10); u.nolkan(); u.jalan(5);
        TEST_ASSERT_TRUE(u.efisiensi() > 0.97); }
}
void t_biaya_sapuan() {   // sapuan ulang saat berjalan: tidak ada gangguan dan daya hilang kecil
    Uji u; u.a.derau = 0.03; u.pasang(12, 30); u.jalan(1790); u.nolkan(); u.jalan(30);
    char s[110]; snprintf(s, sizeof s, "30 detik yang memuat satu sapuan: %.1f%%, induktor terdalam %.2f A, puncak %.1f A", 100 * u.efisiensi(), u.a.ilMin, u.a.iMaks); TEST_MESSAGE(s);
    TEST_ASSERT_EQUAL(Status::JALAN, u.p.status()); TEST_ASSERT_EQUAL(Sebab::TIDAK_ADA, u.p.sebab()); TEST_ASSERT_TRUE(u.a.ilMin > -2); TEST_ASSERT_TRUE(u.efisiensi() > 0.9);
}
// Sinar lemah: energi elko masukan tidak boleh menipu MPPT (3 elko = paling lambat tenang).
static void lemah(int sis, double ocv, double voc, double ci, float iMaks) {
    Uji u; u.a.ocv = ocv; u.a.voc = voc; u.a.isc = 6; u.a.CI = ci; u.a.derau = 0.03; u.pasang(sis, iMaks); u.jalan(12);
    double e[2]; int n = 0; for (double s : {0.08, 0.04}) { u.sinarKe(s, 0.05); u.jalan(60); u.nolkan(); u.jalan(20); e[n++] = u.efisiensi(); }
    char t[110]; snprintf(t, sizeof t, "%dV Voc%.0f %.0f elko: MPPT %.1f%% pada sinar 8%%, %.1f%% pada 4%%", sis, voc, ci * 1e3, 100 * e[0], 100 * e[1]); TEST_MESSAGE(t);
    TEST_ASSERT_EQUAL(Status::JALAN, u.p.status()); TEST_ASSERT_TRUE(e[0] > 0.95); TEST_ASSERT_TRUE(e[1] > 0.90);
}
void t_sinar_lemah() { lemah(12, 12.8, 22, 1e-3, 10); lemah(12, 12.8, 40, 1e-3, 10); lemah(12, 12.8, 90, 1e-3, 10); lemah(12, 12.8, 90, 3e-3, 30); lemah(48, 52, 90, 1e-3, 10); lemah(48, 52, 90, 3e-3, 30); }
void t_batas_keluaran() {  // SD tidak pernah lebih pendek dari jendela bootstrap, duty tidak pernah di atas 92%
    Uji u; u.a.voc = 17; u.a.isc = 5; u.a.ocv = 13.5; u.pasang(12, 30);
    for (int n = 0; n < 15000; n++) { u.a.sinar = n % 3000 < 1500 ? 1 : 0.1; u.langkah();
        if (u.o.sd) { TEST_ASSERT_TRUE(u.o.duty <= PWM_MAKS && u.o.akhirSD <= PWM_PENUH && u.o.akhirSD >= u.o.duty + BAWAH_MIN); } }
}
// Tanpa argumen: semua uji. Dengan "sisa bagi" (mis. 0 6): seperenam saja, supaya bisa dijalankan bersamaan.
int main(int argc, char **argv) {
    int bagi = argc > 2 ? atoi(argv[2]) : 1, sisa = argc > 2 ? atoi(argv[1]) : 0, n = 0;
#define UJI(t) if (n++ % bagi == sisa) RUN_TEST(t)
    UNITY_BEGIN();
    UJI(t_mppt_12_22); UJI(t_mppt_12_40); UJI(t_mppt_12_90); UJI(t_mppt_24_45); UJI(t_mppt_48_90); UJI(t_mppt_12_22_galat);
    UJI(t_batas_arus); UJI(t_sinar_awan); UJI(t_sinar_seketika); UJI(t_tegangan_tetap_lalu_float); UJI(t_malam); UJI(t_lepas_12);
    UJI(t_lepas_48); UJI(t_kunci_setelah_berulang); UJI(t_baterai_salah); UJI(t_alarm); UJI(t_belum_diatur); UJI(t_panas);
    UJI(t_redup_12_22); UJI(t_redup_12_90); UJI(t_redup_48_90); UJI(t_gelap_mendadak); UJI(t_teduh_sapuan); UJI(t_teduh_sejak_awal); UJI(t_biaya_sapuan); UJI(t_batas_keluaran); UJI(t_sinar_lemah);
    return UNITY_END();
}
