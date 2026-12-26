// Firmware MPPT 2 PCB / watt meter DC. ESP32-C3 SuperMini, Arduino core 2.0.17.
// Tugas kendali 2 ms (prioritas tinggi) memegang INA226, ADC panel, PWM, SD, dan PV_ON.
// loop() mengurus layar, tombol, DS18B20, kipas, serial, penyimpanan, dan jaringan (jaringan.cpp).
#include <Arduino.h>
#include <Wire.h>
#include <Preferences.h>
#include <U8g2lib.h>
#include <OneWire.h>
#include <esp_task_wdt.h>
#include <soc/gpio_struct.h>
#include <soc/gpio_sig_map.h>
#include "pin.h"
#include "ina226.h"
#include "inti.h"
#include "jaringan.h"

static const char *VERSI = "0.3.0";
constexpr int   CH_PWM = 0, CH_SD = 1;                              // satu timer LEDC (kanal 0 dan 1), jadi naik bersamaan
constexpr float FAKTOR_BUS = 2.0f * (1.0f + 23500.0f / 830000.0f);  // 47k/47k + hambatan masuk INA226 830k
constexpr float ARAH_ARUS  = -1.0f;                                 // J101 = P- (In+), J102 = negatif baterai (In-): arus isi terbaca negatif di chip
constexpr float FAKTOR_PV  = 48.0f;                                 // (470k + 10k) / 10k

struct Kalibrasi { float v = 1, i = 1, nol = 0, pv = 1; };
struct Ukur { float vbat, ibat, vpv; bool sensor, alarm, sd, pvOn; uint16_t duty, akhirSD; Status st; Tahap th; Sebab sb; float vT; double ahIsi, ahPakai, whIsi, whPakai; uint32_t usMaks, usJeda; bool sapu; };

static Ina226 ina;
static Preferences simpan;
// Dua jenis OLED 128x64 yang alamatnya sama; dipilih saat menyala oleh pasangLayar().
static U8G2_SSD1306_128X64_NONAME_F_HW_I2C layarSsd(U8G2_R0, U8X8_PIN_NONE);
static U8G2_SH1106_128X64_NONAME_F_HW_I2C  layarSh(U8G2_R0, U8X8_PIN_NONE);
static U8G2 *layar = &layarSsd;
enum : uint8_t { LAYAR_AUTO, LAYAR_SSD, LAYAR_SH };
static uint8_t pilihLayar = LAYAR_AUTO, jenisLayar = LAYAR_SSD;
static OneWire kawat(PIN_SUHU);
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

// Dipakai bersama; selalu lewat mux.
static Ukur ukur{};
static Konfig konfBaru; static bool adaKonf = false, mintaBuka = false, mintaNolEnergi = false;
static Kalibrasi kal;
static float suhuB = 0; static bool suhuOkB = false; static uint32_t tSuhuB = 0;
// Hanya loop().
static Konfig konf;
static bool adaLayar = false, catat = false; static uint8_t halaman = 0; static float suhu = 0; static bool suhuOk = false, kipas = false;
static volatile bool alarmISR = false;

// Selagi mengisi, SD digerakkan PWM lewat matriks pin, sehingga menulis register keluaran saja TIDAK mematikannya.
// sdMati() mencabut PWM dari pin: SD langsung ikut register keluaran, yaitu rendah. Aman dipanggil dari ISR.
static inline void IRAM_ATTR sdMati() {
    GPIO.out_w1tc.val = (1u << PIN_SD) | (1u << PIN_PV_ON);
    GPIO.func_out_sel_cfg[PIN_SD].val = SIG_GPIO_OUT_IDX;
}
static void IRAM_ATTR isrAlarm() { sdMati(); alarmISR = true; }

static uint16_t lsbAlarm(const Konfig &k, float kv) {   // sedikit di atas batas firmware, dihitung balik ke satuan register
    if (!konfigSah(k)) return 0x7FFF;
    return (uint16_t)constrain(batasUntuk(k.sistem, k.jenis).lebih * 1.03f / (FAKTOR_BUS * kv) / 0.00125f, 100.0f, 32767.0f);
}

// ---------------------------------------------------------------- tugas kendali
static bool ujiAlarm(uint16_t batas) {   // SD masih rendah: paksa alarm, ALE harus turun, lalu harus naik lagi
    bool ok = ina.pasangAlarm(0); vTaskDelay(3); ok &= digitalRead(PIN_ALE) == LOW;
    ok &= ina.pasangAlarm(batas); vTaskDelay(3); ok &= ina.bersih(); delayMicroseconds(50);
    return ok & (digitalRead(PIN_ALE) == HIGH);
}
static void sambungSd() {                // SD ikut PWM, kecuali alarm sudah lebih dulu datang
    portENTER_CRITICAL(&mux); if (!alarmISR) GPIO.func_out_sel_cfg[PIN_SD].val = LEDC_LS_SIG_OUT0_IDX + CH_SD; portEXIT_CRITICAL(&mux);
}
static void tulisPwm(const Keluaran &o) { // urutan dipilih supaya sela antara dua penulisan tidak memperpanjang MOSFET bawah
    static uint16_t lama = 0; uint16_t sd = o.akhirSD >= PWM_PENUH ? PWM_PENUH - 1 : o.akhirSD;   // ledcWrite: 2047 = tinggi terus
    if (sd < lama) { ledcWrite(CH_SD, sd); ledcWrite(CH_PWM, o.duty); } else { ledcWrite(CH_PWM, o.duty); ledcWrite(CH_SD, sd); }
    lama = sd;
}
static void isiBootstrap() {             // pulsa pendek MOSFET bawah supaya C10 terisi sebelum MOSFET atas dipakai
    ledcWrite(CH_PWM, 0); vTaskDelay(1);
    for (int n = 0; n < 20; n++) {
        portENTER_CRITICAL(&mux); digitalWrite(PIN_SD, HIGH); delayMicroseconds(4); sdMati(); portEXIT_CRITICAL(&mux);
        delayMicroseconds(150);
    }
}
static void tugasKendali(void *) {
    Pengisi otak; Kalibrasi kk; bool sdNyala = false, sensor = false; uint8_t gagal = 0; uint16_t batasAlarm = 0x7FFF, hitung = 0;
    uint32_t usMaks = 0, usJeda = 0, lalu = 0; float vb = 0, ib = 0; double ahI = 0, ahP = 0, whI = 0, whP = 0;
    portENTER_CRITICAL(&mux); ahI = ukur.ahIsi; ahP = ukur.ahPakai; whI = ukur.whIsi; whP = ukur.whPakai; portEXIT_CRITICAL(&mux);
    esp_task_wdt_add(NULL);
    TickType_t bangun = xTaskGetTickCount();
    for (;;) {
        vTaskDelayUntil(&bangun, pdMS_TO_TICKS(2)); esp_task_wdt_reset();
        uint32_t awal = micros(); bool mulaiBaru = false;
        if (lalu && awal - lalu > usJeda) usJeda = awal - lalu;   // jarak antar siklus; seharusnya 2000 us. Naik bila WiFi atau flash menahan kendali
        // setelan baru
        Konfig kb; bool ganti, buka, nolE; Masukan m{};
        portENTER_CRITICAL(&mux);
        ganti = adaKonf; adaKonf = false; kb = konfBaru; kk = kal; buka = mintaBuka; mintaBuka = false; nolE = mintaNolEnergi; mintaNolEnergi = false;
        m.suhu = suhuB; m.suhuOk = suhuOkB && millis() - tSuhuB < 10000;   // loop() tertahan jaringan: suhu lama tidak dipercaya, arus turun ke 30%
        portEXIT_CRITICAL(&mux);
        if (ganti) { sdMati(); ledcWrite(CH_PWM, 0); sdNyala = false; otak.atur(kb); batasAlarm = lsbAlarm(kb, kk.v); sensor = false; }
        if (buka) otak.bukaKunci();
        if (nolE) ahI = ahP = whI = whP = 0;

        // ukur
        float v, i;
        if (!sensor) { if (hitung % 50 == 0) { sensor = ina.mulai() && ina.pasangAlarm(batasAlarm); gagal = 0; } }
        else if (ina.ukur(v, i)) { vb = v * FAKTOR_BUS * kk.v; ib = (ARAH_ARUS * i - kk.nol) * kk.i; gagal = 0; }
        else if (++gagal >= 3) sensor = false;
        if (sensor && hitung % 500 == 250 && !ina.setelanUtuh()) sensor = false;
        hitung++;
        uint32_t mv = 0; for (int n = 0; n < 4; n++) mv += analogReadMilliVolts(PIN_PV);
        m.vbat = vb; m.ibat = ib; m.vpv = mv * 0.25e-3f * FAKTOR_PV * kk.pv; m.sensorOk = sensor;
        m.alarm = sdNyala && (alarmISR || digitalRead(PIN_ALE) == LOW);

        // putuskan
        Keluaran o = otak.langkah(m);
        if (o.sd && !sdNyala) {
            if (!ujiAlarm(batasAlarm)) { otak.gagalMulai(Sebab::ALE_PUTUS); o = {false, false, 0, 0}; }
            else { isiBootstrap(); alarmISR = false; tulisPwm(o); delayMicroseconds(100); sambungSd(); sdNyala = true; }
            bangun = xTaskGetTickCount(); mulaiBaru = true;
        } else if (o.sd) {
            tulisPwm(o); digitalWrite(PIN_PV_ON, o.pvOn && !alarmISR);
        }
        if (!o.sd) { sdMati(); if (sdNyala) delayMicroseconds(5); ledcWrite(CH_PWM, 0); sdNyala = false; }  // SD dulu, baru PWM

        if (sensor) {
            double jam = DT / 3600.0, p = (double)vb * ib;
            if (ib > 0.005f) { ahI += ib * jam; whI += p * jam; } else if (ib < -0.005f) { ahP -= ib * jam; whP -= p * jam; }
        }
        uint32_t lama = micros() - awal; if (!mulaiBaru && !ganti && lama > usMaks) usMaks = lama;
        lalu = mulaiBaru || ganti ? 0 : awal;
        portENTER_CRITICAL(&mux);
        ukur = {vb, ib, m.vpv, sensor, m.alarm, sdNyala, o.pvOn, o.duty, o.akhirSD, otak.status(), otak.tahap(), otak.sebab(), otak.target(), ahI, ahP, whI, whP, usMaks, usJeda, otak.menyapu()};
        portEXIT_CRITICAL(&mux);
    }
}
static Ukur ambil() { portENTER_CRITICAL(&mux); Ukur u = ukur; portEXIT_CRITICAL(&mux); return u; }

// ---------------------------------------------------------------- penyimpanan
static void kirimKonf() { portENTER_CRITICAL(&mux); konfBaru = konf; adaKonf = true; portEXIT_CRITICAL(&mux); }
static void simpanKonf() {
    simpan.putUChar("sis", konf.sistem); simpan.putUChar("jenis", (uint8_t)konf.jenis); simpan.putFloat("imaks", konf.iMaks); simpan.putBool("isi", konf.isi);
    kirimKonf();
}
static void simpanKal(const Kalibrasi &b) {
    portENTER_CRITICAL(&mux); kal = b; portEXIT_CRITICAL(&mux);
    simpan.putBytes("kal", &b, sizeof b); kirimKonf();   // batas alarm ikut dihitung ulang
}
static void simpanEnergi() { Ukur u = ambil(); double e[4] = {u.ahIsi, u.ahPakai, u.whIsi, u.whPakai}; simpan.putBytes("energi", e, sizeof e); }

// ---------------------------------------------------------------- suhu dan kipas
static void urusSuhu() {
    static uint32_t t = 0; static bool minta = false; static uint8_t gagal = 0;
    if (millis() - t < 1000) return;
    t = millis();
    if (minta) {
        uint8_t d[9]; bool ok = kawat.reset();
        if (ok) { kawat.skip(); kawat.write(0xBE); kawat.read_bytes(d, 9); ok = OneWire::crc8(d, 8) == d[8] && d[4] != 0; }
        if (ok) { float s = (int16_t)(d[1] << 8 | d[0]) / 16.0f; ok = s != 85.0f || suhu > 70; if (ok) suhu = s; }
        gagal = ok ? 0 : gagal < 9 ? gagal + 1 : 9; if (ok) suhuOk = true; else if (gagal >= 3) suhuOk = false;
        portENTER_CRITICAL(&mux); suhuB = suhu; suhuOkB = suhuOk; tSuhuB = t; portEXIT_CRITICAL(&mux);
    }
    if (kawat.reset()) { kawat.skip(); kawat.write(0x44); } minta = true;
    Ukur u = ambil();
    kipas = suhuOk ? suhu > (kipas ? 40 : 45) : u.sd;      // tanpa sensor: kipas menyala selama mengisi
    digitalWrite(PIN_KIPAS, kipas);
}

// ---------------------------------------------------------------- layar dan tombol
static uint8_t kenaliLayar(uint8_t alamat) {   // 4 bit bawah byte status: SH1106 = 0 atau 8, SSD1306 = 3 sampai 7 (cara Meshtastic)
    uint8_t lama = 0xFF;
    for (int n = 0; n < 4; n++) {              // percaya hanya bila dua bacaan berturut-turut sama
        Wire.beginTransmission(alamat); Wire.write((uint8_t)0); Wire.endTransmission();
        if (Wire.requestFrom(alamat, (uint8_t)1) != 1) continue;
        uint8_t r = Wire.read() & 0x0F; if (r == lama) return r == 0 || r == 8 ? LAYAR_SH : LAYAR_SSD;
        lama = r;
    }
    return LAYAR_SSD;
}
static void pasangLayar() {
    adaLayar = false;
    for (uint8_t alamat : {0x3C, 0x3D}) {
        Wire.beginTransmission(alamat); if (Wire.endTransmission() != 0) continue;
        jenisLayar = pilihLayar == LAYAR_AUTO ? kenaliLayar(alamat) : pilihLayar;
        layar = jenisLayar == LAYAR_SH ? (U8G2 *)&layarSh : (U8G2 *)&layarSsd;
        layar->setI2CAddress(alamat << 1); layar->setBusClock(400000); adaLayar = layar->begin(); return;
    }
}
static const char *namaLayar() { return !adaLayar ? "tidak ada" : jenisLayar == LAYAR_SH ? "SH1106" : "SSD1306"; }
static void gambar() {
    static uint32_t t = 0; if (!adaLayar || millis() - t < 300) return;
    t = millis();
    Ukur u = ambil(); char s[28];
    layar->clearBuffer();
    if (halaman == 0) {
        layar->setFont(u8g2_font_logisoso16_tr);
        snprintf(s, sizeof s, "%.2fV", u.vbat); layar->drawStr(0, 17, s);
        snprintf(s, sizeof s, "%.2fA", u.ibat); layar->drawStr(0, 38, s);
        layar->setFont(u8g2_font_6x12_tr);
        snprintf(s, sizeof s, "%.1fW", u.vbat * u.ibat); layar->drawStr(80, 12, s);
        snprintf(s, sizeof s, "PV%.1f", u.vpv); layar->drawStr(80, 26, s);
        if (suhuOk) { snprintf(s, sizeof s, "%.0fC", suhu); layar->drawStr(80, 38, s); }
        snprintf(s, sizeof s, "%s %s", nama(u.st), u.st == Status::JALAN ? nama(u.th) : u.sb != Sebab::TIDAK_ADA ? nama(u.sb) : ""); layar->drawStr(0, 60, s);
    } else if (halaman == 1) {
        layar->setFont(u8g2_font_6x12_tr); layar->drawStr(0, 11, "ENERGI");
        snprintf(s, sizeof s, "Isi   %.2f Ah", u.ahIsi); layar->drawStr(0, 25, s); snprintf(s, sizeof s, "      %.1f Wh", u.whIsi); layar->drawStr(0, 37, s);
        snprintf(s, sizeof s, "Pakai %.2f Ah", u.ahPakai); layar->drawStr(0, 50, s); snprintf(s, sizeof s, "      %.1f Wh", u.whPakai); layar->drawStr(0, 62, s);
    } else if (halaman == 3) {
        char b[4][24]; jaringanBaris(b); layar->setFont(u8g2_font_6x12_tr);
        for (int n = 0; n < 4; n++) layar->drawStr(0, 11 + n * 16, b[n]);
    } else {
        layar->setFont(u8g2_font_6x12_tr);
        snprintf(s, sizeof s, "Aki %uV %s %.0fA", konf.sistem, konf.jenis == Jenis::LFP ? "LFP" : "AGM", konf.iMaks); layar->drawStr(0, 11, konf.sistem ? s : "Aki belum diatur");
        snprintf(s, sizeof s, "Target %.2f V", u.vT); layar->drawStr(0, 25, s);
        snprintf(s, sizeof s, "Duty %.1f%% PV_ON %d", u.duty * 100.0f / PWM_PENUH, u.pvOn); layar->drawStr(0, 38, s);
        snprintf(s, sizeof s, "Isi %s  v%s", konf.isi ? "aktif" : "mati", VERSI); layar->drawStr(0, 52, s);
    }
    layar->sendBuffer();
}
static bool ubahIsi(bool nyala) {
    if (nyala && !konfigSah(konf)) return false;
    konf.isi = nyala; simpanKonf(); return true;
}
static void urusTombol() {   // pendek: ganti halaman. Tahan 3 detik: buka kunci, atau nyala/matikan pengisian
    static uint32_t t0 = 0; static bool lama = false; bool tekan = digitalRead(PIN_TOMBOL) == LOW;
    if (tekan && !t0) { t0 = millis() | 1; lama = false; }
    else if (tekan && !lama && millis() - t0 > 3000) {
        lama = true;
        if (ambil().st == Status::KUNCI) { portENTER_CRITICAL(&mux); mintaBuka = true; portEXIT_CRITICAL(&mux); } else ubahIsi(!konf.isi);
    } else if (!tekan && t0) { if (!lama && millis() - t0 > 30) halaman = (halaman + 1) % 4; t0 = 0; }
}

// ---------------------------------------------------------------- perintah serial dan web
static void cetak() {
    Ukur u = ambil();
    Serial.printf("%s %s sebab=%s Vbat=%.3f Ibat=%.3f P=%.1f Vpv=%.2f duty=%u sd=%u target=%.2f pvOn=%d sensor=%d suhu=%s%.1f\n", nama(u.st), nama(u.th), nama(u.sb),
        u.vbat, u.ibat, u.vbat * u.ibat, u.vpv, u.duty, u.akhirSD, u.vT, u.pvOn, u.sensor, suhuOk ? "" : "(tidak ada)", suhu);
}
void isiLaporan(Laporan &l) {
    Ukur u = ambil(); Batas b = konfigSah(konf) ? batasUntuk(konf.sistem, konf.jenis) : Batas{};
    l.vbat = u.vbat; l.ibat = u.ibat; l.vpv = u.vpv; l.suhu = suhu; l.suhuOk = suhuOk; l.target = b.lebih ? u.vT : 0; l.lebih = b.lebih; l.iMaks = konf.iMaks;
    l.kalV = kal.v; l.kalI = kal.i; l.kalNol = kal.nol; l.kalPv = kal.pv; l.ahIsi = u.ahIsi; l.ahPakai = u.ahPakai; l.whIsi = u.whIsi; l.whPakai = u.whPakai;
    l.sensor = u.sensor; l.pvOn = u.pvOn; l.kipas = kipas; l.isi = konf.isi; l.sapu = u.sapu; l.duty = u.duty; l.akhirSD = u.akhirSD; l.sistem = konf.sistem; l.siklus = u.usMaks; l.jeda = u.usJeda; l.reset = (int)esp_reset_reason();
    l.versi = VERSI; l.status = nama(u.st); l.tahap = nama(u.th); l.sebab = nama(u.sb); l.jenis = konf.jenis == Jenis::LFP ? "lfp" : "agm"; l.layar = namaLayar();
    l.layarPilih = pilihLayar == LAYAR_SSD ? "ssd" : pilihLayar == LAYAR_SH ? "sh" : "auto";
}
String jalankan(String s) {   // jawaban diawali "OK" atau "DITOLAK"
    s.trim(); s.toLowerCase(); int sp = s.indexOf(' '); String c = sp < 0 ? s : s.substring(0, sp), a = sp < 0 ? "" : s.substring(sp + 1); float x = a.toFloat();
    Ukur u = ambil(); Kalibrasi kb = kal; bool ok = true; const char *alasan = "perintah tidak dikenal";
    if (c == "status") {
        cetak(); Serial.printf("aki=%u jenis=%s arus=%.1f isi=%d | isi %.3f Ah %.1f Wh, pakai %.3f Ah %.1f Wh | kal v=%.4f i=%.4f nol=%.4f pv=%.4f | siklus maks %u us dari 2000, jarak maks %u us | layar %s%s\n", konf.sistem,
            konf.jenis == Jenis::LFP ? "lfp" : "agm", konf.iMaks, konf.isi, u.ahIsi, u.whIsi, u.ahPakai, u.whPakai, kal.v, kal.i, kal.nol, kal.pv, (unsigned)u.usMaks, (unsigned)u.usJeda, namaLayar(), pilihLayar == LAYAR_AUTO ? " (otomatis)" : " (manual)");
        char b[4][24]; jaringanBaris(b); Serial.printf("%s | %s | %s | %s\n", b[0], b[1], b[2], b[3]);
        return "OK";
    }
    // Mengganti baterai selalu mematikan pengisian; nyalakan lagi dengan sengaja.
    else if (c == "aki" && (x == 12 || x == 24 || x == 48)) { konf.sistem = (uint8_t)x; konf.isi = false; simpanKonf(); }
    else if (c == "jenis" && (a == "lfp" || a == "agm")) { konf.jenis = a == "lfp" ? Jenis::LFP : Jenis::AGM; konf.isi = false; simpanKonf(); }
    else if (c == "arus" && x >= 1 && x <= I_MUTLAK) { konf.iMaks = x; simpanKonf(); if (x > 10) Serial.printf("AWAS: %.0f A perlu %d elko masukan.\n", x, x > 20 ? 3 : 2); }
    else if (c == "isi" && (a == "1" || a == "0")) { ok = ubahIsi(a == "1"); alasan = "pilih sistem baterai dulu"; }
    else if (c == "buka") { portENTER_CRITICAL(&mux); mintaBuka = true; portEXIT_CRITICAL(&mux); }
    else if (c == "log" && (a == "1" || a == "0")) catat = a == "1";
    else if (c == "layar" && (a == "auto" || a == "ssd" || a == "sh")) {
        pilihLayar = a == "ssd" ? LAYAR_SSD : a == "sh" ? LAYAR_SH : LAYAR_AUTO; simpan.putUChar("layar", pilihLayar); pasangLayar(); Serial.printf("layar: %s\n", namaLayar());
    }
    else if (c == "nolenergi") { portENTER_CRITICAL(&mux); mintaNolEnergi = true; portEXIT_CRITICAL(&mux); delay(20); simpanEnergi(); }
    else if (c == "wifiap") jaringanSendiri();
    else if (c == "hapussandi") jaringanHapusSandi();
    // Kalibrasi hanya saat driver mati. Koreksi dibatasi: di luar itu berarti rangkaian salah, bukan perlu kalibrasi.
    else if (!u.sd && c == "kalv"  && u.vbat > 5 && fabsf(kal.v * x / u.vbat - 1) < 0.10f) { kb.v *= x / u.vbat; simpanKal(kb); }
    else if (!u.sd && c == "kalpv" && u.vpv > 10 && fabsf(kal.pv * x / u.vpv - 1) < 0.10f) { kb.pv *= x / u.vpv; simpanKal(kb); }
    else if (!u.sd && c == "kali"  && fabsf(u.ibat) > 0.5f && fabsf(kal.i * x / u.ibat - 1) < 0.10f) { kb.i *= x / u.ibat; simpanKal(kb); }
    else if (!u.sd && c == "nol"   && fabsf(u.ibat / kal.i + kal.nol) < 0.5f) { kb.nol = u.ibat / kal.i + kal.nol; simpanKal(kb); }
    else {
        ok = false;
        if (c.startsWith("kal") || c == "nol") alasan = u.sd ? "matikan pengisian dulu" : "nilai terlalu jauh dari bacaan (maks 10%), periksa rangkaian";
    }
    return ok ? "OK" : String("DITOLAK: ") + alasan;
}
static void perintahSerial(const String &s) {
    String h = jalankan(s); Serial.println(h);
    if (!h.startsWith("OK")) Serial.println("status | aki 12/24/48 | jenis lfp/agm | arus 1-30 | isi 1/0 | buka | log 1/0 | nolenergi | layar auto/ssd/sh | wifiap | hapussandi\n"
                                            "kalibrasi (pengisian mati): kalv <V multimeter> | kalpv <V> | kali <A> | nol (tanpa beban)");
}
static void urusSerial() {
    static String b;
    while (Serial.available()) { char c = Serial.read(); if (c == '\n' || c == '\r') { if (b.length()) perintahSerial(b); b = ""; } else if (b.length() < 40) b += c; }
    static uint32_t t = 0; if (catat && millis() - t >= 1000) { t = millis(); cetak(); }
}

// ----------------------------------------------------------------
void setup() {
    // Pertama-tama pastikan driver mati, sebelum apa pun yang lain.
    digitalWrite(PIN_SD, LOW); pinMode(PIN_SD, OUTPUT); digitalWrite(PIN_PV_ON, LOW); pinMode(PIN_PV_ON, OUTPUT); sdMati();
    ledcSetup(CH_PWM, 39000, 11); ledcWrite(CH_PWM, 0); ledcAttachPin(PIN_PWM, CH_PWM);
    ledcSetup(CH_SD, 39000, 11); ledcWrite(CH_SD, 0); ledcAttachPin(PIN_SD, CH_SD); sdMati();   // kanal disiapkan (duty 0), lalu pin dilepas lagi
    pinMode(PIN_KIPAS, OUTPUT); digitalWrite(PIN_KIPAS, LOW);
    pinMode(PIN_TOMBOL, INPUT_PULLUP); pinMode(PIN_ALE, INPUT_PULLUP); pinMode(PIN_AUX, INPUT);
    analogSetPinAttenuation(PIN_PV, ADC_11db);
    Serial.begin(115200); Serial.setTxTimeoutMs(0);       // tanpa USB tidak boleh menahan program

    simpan.begin("mppt", false);
    konf.sistem = simpan.getUChar("sis", 0); konf.jenis = (Jenis)simpan.getUChar("jenis", 0); konf.iMaks = simpan.getFloat("imaks", 5); konf.isi = simpan.getBool("isi", false);
    if (!konfigSah(konf)) konf.isi = false;
    Kalibrasi kb; if (simpan.getBytes("kal", &kb, sizeof kb) == sizeof kb) kal = kb;
    double e[4]; if (simpan.getBytes("energi", e, sizeof e) == sizeof e) { ukur.ahIsi = e[0]; ukur.ahPakai = e[1]; ukur.whIsi = e[2]; ukur.whPakai = e[3]; }

    Wire.setPins(PIN_SDA, PIN_SCL); Wire.begin(PIN_SDA, PIN_SCL, 400000); Wire.setTimeOut(10);
    pilihLayar = simpan.getUChar("layar", LAYAR_AUTO); if (pilihLayar > LAYAR_SH) pilihLayar = LAYAR_AUTO;
    pasangLayar();

    attachInterrupt(PIN_ALE, isrAlarm, FALLING);
    esp_task_wdt_init(2, true);                           // kendali macet > 2 s: reset, semua pin lepas, driver mati
    kirimKonf();
    xTaskCreate(tugasKendali, "kendali", 6144, nullptr, 19, nullptr);   // di atas lalu lintas jaringan (lwIP 18); hanya driver radio (23) yang lebih tinggi
    jaringanMulai(simpan);
    Serial.printf("MPPT 2 PCB v%s, reset=%d, aki=%u, isi=%d\n", VERSI, (int)esp_reset_reason(), konf.sistem, konf.isi);
}
void loop() {
    urusSerial(); urusTombol(); urusSuhu(); gambar(); jaringanUrus();
    static uint32_t t = 0; if (millis() - t > 1800000UL) { t = millis(); simpanEnergi(); }   // 30 menit, menghemat flash
    delay(5);
}
