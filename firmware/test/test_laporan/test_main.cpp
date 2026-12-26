// Uji JSON web, data Home Assistant, dan riwayat 48 jam. Dengan argumen "cetak": menulis contoh JSON untuk diperiksa program lain.
#include <unity.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "laporan.h"
void setUp() {} void tearDown() {}

static Laporan contoh() {
    Laporan l; l.vbat = 13.62f; l.ibat = 9.1f; l.vpv = 34.6f; l.suhu = 47.2f; l.suhuOk = true; l.duty = 818; l.akhirSD = 2048; l.target = 14.2f; l.lebih = 14.8f; l.iMaks = 10; l.sistem = 12;
    l.versi = "0.3.0"; l.status = "ISI"; l.tahap = "BULK"; l.sebab = "-"; l.jenis = "lfp"; l.layar = "SH1106"; l.layarPilih = "auto"; l.jar = "router"; l.jarSt = "router"; l.haSt = "sambung";
    l.ssid = "Wi\"Fi\\ Rumah"; l.apnama = "MPPT-2PCB"; l.ip = "192.168.1.9"; l.host = "homeassistant.local"; l.port = 1883; l.pengguna = "mppt";
    l.nLog = 10; for (int i = 0; i < 10; i++) { l.log[i] = "Sapuan MPPT selesai, panel 134.5 V, dan \"kutip\""; l.logT[i] = 4000000000u; }
    return l;
}
static void uji_json_muat_dan_kutip() {
    static char b[2600]; Laporan l = contoh(); size_t n = tulisWeb(b, sizeof b, l);
    TEST_ASSERT_TRUE(n > 0 && n == strlen(b)); TEST_ASSERT_NOT_NULL(strstr(b, "Wi\\\"Fi\\\\ Rumah"));
    // kasus terpanjang: semua nama 32 huruf kutip (menjadi dua kali lipat)
    char q[33], h[65]; memset(q, '"', 32); q[32] = 0; memset(h, '\\', 64); h[64] = 0; l.ssid = l.apnama = l.pengguna = q; l.host = h; l.ahIsi = l.whIsi = l.ahPakai = l.whPakai = 99999999;
    TEST_ASSERT_TRUE(tulisWeb(b, sizeof b, l) > 0);
    TEST_ASSERT_EQUAL(0, tulisWeb(b, 300, l));                          // tidak muat: 0, bukan JSON terpotong
}
static void uji_json_angka_rusak() {
    char b[2600]; Laporan l = contoh(); l.vbat = NAN; l.vpv = INFINITY; l.suhuOk = false; TEST_ASSERT_TRUE(tulisWeb(b, sizeof b, l) > 0);
    TEST_ASSERT_NOT_NULL(strstr(b, "\"vbat\":null")); TEST_ASSERT_NOT_NULL(strstr(b, "\"vpv\":null")); TEST_ASSERT_NOT_NULL(strstr(b, "\"suhu\":null"));
}
static void uji_ha_lengkap() {                                         // tiap data yang dikenalkan harus benar-benar dikirim
    char d[1200], t[72], b[1200], k[40]; TEST_ASSERT_TRUE(tulisHa(d, sizeof d, contoh()) > 0); TEST_ASSERT_EQUAL(18, jumlahHa());
    for (int i = 0; i < jumlahHa(); i++) {
        TEST_ASSERT_TRUE(tulisKenalHa(t, sizeof t, b, sizeof b, i, "a1b2c3", "0.3.0") > 0);
        const char *p = strstr(b, "value_json.") + 11; int n = 0; k[n++] = '"'; while (*p != ' ') k[n++] = *p++; strcpy(k + n, "\":"); TEST_ASSERT_NOT_NULL_MESSAGE(strstr(d, k), k);
    }
}
static void uji_riwayat_rata_dan_negatif() {
    static Riwayat r; for (uint32_t s = 0; s < 900; s++) r.tambah(s, 13, s < 300 ? 2 : -1, 30, 40, 45, s < 600);
    TEST_ASSERT_EQUAL(2, r.jumlah()); TEST_ASSERT_EQUAL(300, r.ke(0).t); TEST_ASSERT_EQUAL(260, r.ke(0).p); TEST_ASSERT_EQUAL(-130, r.ke(1).p); TEST_ASSERT_EQUAL(-100, r.ke(1).ib);
    r.tambah(900, 13, 0, 0, 0, 0, false); TEST_ASSERT_EQUAL(SUHU_KOSONG, r.ke(2).suhu);
    char b[80]; TEST_ASSERT_TRUE(tulisCuplik(b, sizeof b, r.ke(0)) > 0); TEST_ASSERT_EQUAL_STRING("300;26.0;13.000;2.00;30.0;40.0;45.0\n", b);
}
static void uji_riwayat_berputar() {
    static Riwayat r; for (uint32_t s = 0; s < 700u * 300; s += 60) r.tambah(s, 13, 1, 30, 40, 45, true);
    TEST_ASSERT_EQUAL(576, r.jumlah()); for (int i = 1; i < 576; i++) TEST_ASSERT_EQUAL(300, r.ke(i).t - r.ke(i - 1).t); TEST_ASSERT_EQUAL(699 * 300, r.ke(575).t);
}
static void uji_riwayat_ada_jeda() {                                   // sensor hilang 1 jam: tidak ada baris karangan
    static Riwayat r; for (uint32_t s = 0; s < 600; s++) r.tambah(s, 13, 1, 30, 40, 45, true); for (uint32_t s = 4200; s < 4800; s++) r.tambah(s, 13, 1, 30, 40, 45, true);
    TEST_ASSERT_EQUAL(3, r.jumlah()); TEST_ASSERT_EQUAL(600, r.ke(1).t); TEST_ASSERT_EQUAL(4500, r.ke(2).t);
}
int main(int c, char **v) {
    if (c > 1) { static char b[2600], t[72]; Laporan l = contoh(); tulisWeb(b, sizeof b, l); puts(b); tulisHa(b, sizeof b, l); puts(b); for (int i = 0; i < jumlahHa(); i++) { tulisKenalHa(t, sizeof t, b, sizeof b, i, "a1b2c3", "0.3.0"); puts(b); } return 0; }
    UNITY_BEGIN(); RUN_TEST(uji_json_muat_dan_kutip); RUN_TEST(uji_json_angka_rusak); RUN_TEST(uji_ha_lengkap); RUN_TEST(uji_riwayat_rata_dan_negatif); RUN_TEST(uji_riwayat_berputar); RUN_TEST(uji_riwayat_ada_jeda);
    return UNITY_END();
}
