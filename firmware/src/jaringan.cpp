#include "jaringan.h"
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <mqtt_client.h>
#include "halaman.h"

static WebServer web(80);
static Preferences *simpan;
static struct { bool router, ha; uint16_t port; char ssid[33], sandi[65], apnama[33], apsandi[65], kunci[33], host[65], pengguna[33], psandi[65]; } j;
static char id[7], ipTeks[16];
static bool apNyala = false; static uint32_t tGanti = 0;    // tGanti: pasang ulang jaringan setelah jawaban web terkirim
static Riwayat riwayat;
static struct { uint32_t t; char s[44]; } kejadian[10]; static int nKejadian = 0;
static char buf[2600];

static uint32_t detik() { return (uint32_t)(esp_timer_get_time() / 1000000); }
static void catat(const char *s) {
    for (int i = 9; i > 0; i--) kejadian[i] = kejadian[i - 1];
    kejadian[0].t = detik(); strlcpy(kejadian[0].s, s, sizeof kejadian[0].s); if (nKejadian < 10) nKejadian++;
}

// ---------------------------------------------------------------- WiFi
static void apMulai() { if (!apNyala) { WiFi.softAP(j.apnama, j.apsandi); apNyala = true; } }
static void wifiPasang() {
    MDNS.end(); WiFi.disconnect(); WiFi.softAPdisconnect(true); apNyala = false;
    if (j.router && j.ssid[0]) { WiFi.mode(WIFI_STA); WiFi.begin(j.ssid, j.sandi); } else { WiFi.mode(WIFI_AP); apMulai(); }
    WiFi.setTxPower(WIFI_POWER_8_5dBm);              // antena C3 SuperMini sering gagal tersambung di daya penuh; juga menghemat puncak arus 5 V
    MDNS.begin("mppt"); MDNS.addService("http", "tcp", 80);
}
static bool diRouter() { return j.router && WiFi.status() == WL_CONNECTED; }
static void urusWifi() {
    static uint32_t t = 0, tCoba = 0, tPutus = 0; static bool dulu = false; uint32_t kini = millis();
    if (tGanti && (int32_t)(kini - tGanti) >= 0) { tGanti = 0; wifiPasang(); tCoba = tPutus = kini; dulu = false; }
    if (kini - t < 500) return;
    t = kini;
    if (!j.router || !j.ssid[0]) return;
    bool sambung = diRouter();
    if (sambung != dulu) { catat(sambung ? "Tersambung ke router" : "Sambungan router putus"); dulu = sambung; tPutus = tCoba = kini; }
    if (sambung) { if (apNyala && kini - tPutus > 15000 && !WiFi.softAPgetStationNum()) { WiFi.softAPdisconnect(true); WiFi.mode(WIFI_STA); apNyala = false; } return; }
    if (!apNyala && kini - tPutus > 45000) { WiFi.mode(WIFI_AP_STA); apMulai(); catat("Router hilang, WiFi alat dinyalakan"); }
    // Mencari router mengganggu WiFi alat, jadi tidak mencoba selagi ada HP yang tersambung ke alat.
    if (kini - tCoba > (apNyala ? 60000u : 15000u) && !(apNyala && WiFi.softAPgetStationNum())) { tCoba = kini; WiFi.disconnect(); WiFi.begin(j.ssid, j.sandi); }
}

// ---------------------------------------------------------------- MQTT (tugas esp-mqtt sendiri; di sini hanya mengantre)
static esp_mqtt_client_handle_t mq = nullptr; static volatile bool mqSambung = false, mqBaru = false; static char tData[24], tAda[24];
static void mqKejadian(void *, esp_event_base_t, int32_t ev, void *) {
    if (ev == MQTT_EVENT_CONNECTED) { mqSambung = true; mqBaru = true; } else if (ev == MQTT_EVENT_DISCONNECTED) mqSambung = false;
}
static void mqLepas() { if (mq) { esp_mqtt_client_destroy(mq); mq = nullptr; } mqSambung = mqBaru = false; }
static void urusMqtt() {
    static uint32_t t = 0; static int kenal = 99; uint32_t kini = millis();
    if (!j.ha || !j.host[0] || !diRouter()) return;
    if (!mq) {
        esp_mqtt_client_config_t c = {}; c.host = j.host; c.port = j.port; c.username = j.pengguna; c.password = j.psandi; c.transport = MQTT_TRANSPORT_OVER_TCP;
        c.lwt_topic = tAda; c.lwt_msg = "offline"; c.lwt_retain = 1; c.keepalive = 30; c.network_timeout_ms = 4000; c.reconnect_timeout_ms = 15000; c.task_prio = 2;
        mq = esp_mqtt_client_init(&c); if (!mq) return;
        esp_mqtt_client_register_event(mq, (esp_mqtt_event_id_t)ESP_EVENT_ANY_ID, mqKejadian, nullptr); esp_mqtt_client_start(mq); return;
    }
    if (!mqSambung) return;
    if (mqBaru) { mqBaru = false; kenal = 0; t = 0; esp_mqtt_client_enqueue(mq, tAda, "online", 0, 1, 1, true); catat("Home Assistant (MQTT) tersambung"); }
    if (kini - t < (kenal < jumlahHa() ? 100u : 5000u)) return;     // pesan pengenalan dikirim satu per satu supaya tidak menumpuk
    t = kini;
    if (kenal < jumlahHa()) {
        char topik[72]; Laporan l; isiLaporan(l);
        if (tulisKenalHa(topik, sizeof topik, buf, sizeof buf, kenal, id, l.versi)) esp_mqtt_client_enqueue(mq, topik, buf, 0, 1, 1, true);
        kenal++; if (kenal == jumlahHa()) t = kini - 5000; return;
    }
    Laporan l; isiLaporan(l); l.rssi = WiFi.RSSI();
    if (tulisHa(buf, sizeof buf, l)) esp_mqtt_client_enqueue(mq, tData, buf, 0, 0, 0, true);
}

// ---------------------------------------------------------------- halaman web
// Header X-Sandi wajib ada (boleh kosong): situs lain yang dibuka di browser yang sama tidak bisa mengirimnya.
static bool izin() {
    static uint32_t tSalah = 0;
    if (!web.hasHeader("X-Sandi")) { web.send(403, "text/plain", "DITOLAK: buka lewat halaman alat"); return false; }
    if (!j.kunci[0]) return true;
    if (tSalah && millis() - tSalah < 1000) { web.send(429, "text/plain", "DITOLAK: tunggu sebentar"); return false; }
    if (web.header("X-Sandi") == j.kunci) { tSalah = 0; return true; }
    tSalah = millis() | 1; web.send(401, "text/plain", "DITOLAK: sandi salah"); return false;
}
static bool ambilTeks(const char *nama, char *ke, size_t n, size_t minimal, bool kosongTetap) {   // false = tidak sah
    if (!web.hasArg(nama)) return true;
    String s = web.arg(nama); if (!s.length() && kosongTetap) return true;
    if (s.length() >= n || (s.length() && s.length() < minimal)) return false;
    for (char c : s) if ((uint8_t)c < 32) return false;
    strlcpy(ke, s.c_str(), n); return true;
}
static void simpanJar() {
    simpan->putBool("router", j.router); simpan->putString("ssid", j.ssid); simpan->putString("sandi", j.sandi); simpan->putString("apnama", j.apnama); simpan->putString("apsandi", j.apsandi);
    simpan->putString("kunci", j.kunci); simpan->putBool("ha", j.ha); simpan->putString("mqhost", j.host); simpan->putUShort("mqport", j.port); simpan->putString("mquser", j.pengguna); simpan->putString("mqsandi", j.psandi);
}
static void webData() {
    Laporan l; isiLaporan(l); bool r = diRouter();
    l.nyala = detik(); l.memori = ESP.getFreeHeap(); l.rssi = r ? WiFi.RSSI() : 0; l.kunci = j.kunci[0]; l.ssid = j.ssid; l.apnama = j.apnama;
    l.jar = j.router ? "router" : "ap"; l.jarSt = r ? "router" : j.router ? (apNyala ? "cadangan" : "mencari") : "ap";
    strlcpy(ipTeks, (r ? WiFi.localIP() : WiFi.softAPIP()).toString().c_str(), sizeof ipTeks); l.ip = ipTeks;
    l.ha = j.ha; l.host = j.host; l.port = j.port; l.pengguna = j.pengguna; l.haSt = !j.ha ? "mati" : !r ? "router" : mqSambung ? "sambung" : "mencari";
    l.nLog = nKejadian; for (int i = 0; i < nKejadian; i++) { l.log[i] = kejadian[i].s; l.logT[i] = kejadian[i].t; }
    size_t n = tulisWeb(buf, sizeof buf, l);
    if (n) web.send_P(200, "application/json", buf, n); else web.send(500, "text/plain", "JSON tidak muat");
}
static void webRiwayat() {
    web.setContentLength(CONTENT_LENGTH_UNKNOWN); web.send(200, "text/plain", ""); size_t n = 0;
    for (int i = 0; i < riwayat.jumlah(); i++) { n += tulisCuplik(buf + n, sizeof buf - n, riwayat.ke(i)); if (n > sizeof buf - 80) { web.sendContent(buf, n); n = 0; } }
    if (n) web.sendContent(buf, n);
    web.sendContent("", 0);
}
static void webPerintah() {
    if (!izin()) return;
    String s = web.arg("plain"); if (s.length() > 40) { web.send(400, "text/plain", "DITOLAK: terlalu panjang"); return; }
    String h = jalankan(s); if (h.startsWith("OK")) catat(("Web: " + s).c_str());
    web.send(h.startsWith("OK") ? 200 : 400, "text/plain", h);
}
static void webJaringan() {
    if (!izin()) return;
    auto b = j; b.router = web.arg("jar") == "router";
    bool ok = ambilTeks("ssid", b.ssid, sizeof b.ssid, 1, false) && ambilTeks("sandi", b.sandi, sizeof b.sandi, 8, true) && ambilTeks("apnama", b.apnama, sizeof b.apnama, 1, true)
           && ambilTeks("apsandi", b.apsandi, sizeof b.apsandi - 1, 8, true) && ambilTeks("kunci", b.kunci, sizeof b.kunci, 4, true);
    if (strcmp(b.ssid, j.ssid) && !web.arg("sandi").length()) b.sandi[0] = 0;     // router lain tanpa sandi = jaringan terbuka
    for (const char *p = b.kunci; *p; p++) if (*p <= 32 || *p > 126) ok = false;  // dikirim lewat header, jadi huruf biasa tanpa spasi
    if (!ok || (b.router && !b.ssid[0])) { web.send(400, "text/plain", "DITOLAK: periksa nama WiFi, sandi WiFi minimal 8 huruf, sandi setelan 4 sampai 32 huruf tanpa spasi"); return; }
    bool pindah = b.router != j.router || strcmp(b.ssid, j.ssid) || strcmp(b.sandi, j.sandi) || strcmp(b.apnama, j.apnama) || strcmp(b.apsandi, j.apsandi);
    j = b; simpanJar(); web.send(200, "text/plain", pindah ? "OK pindah" : "OK");
    if (pindah) { mqLepas(); tGanti = (millis() + 1500) | 1; }
}
static void webHa() {
    if (!izin()) return;
    auto b = j; b.ha = web.arg("ha") == "1"; long port = web.arg("port").toInt();
    bool ok = ambilTeks("host", b.host, sizeof b.host, 1, false) && ambilTeks("pengguna", b.pengguna, sizeof b.pengguna, 1, false) && ambilTeks("psandi", b.psandi, sizeof b.psandi, 1, true) && port > 0 && port < 65536;
    if (!ok || (b.ha && !b.host[0])) { web.send(400, "text/plain", "DITOLAK: periksa alamat broker dan port"); return; }
    b.port = port; j = b; simpanJar(); web.send(200, "text/plain", "OK");
    if (mqSambung) { esp_mqtt_client_publish(mq, tAda, "offline", 0, 0, 1); } mqLepas();
}

// ---------------------------------------------------------------- dipanggil main.cpp
void jaringanMulai(Preferences &p) {
    simpan = &p; uint8_t m[6]; esp_read_mac(m, ESP_MAC_WIFI_STA); snprintf(id, sizeof id, "%02x%02x%02x", m[3], m[4], m[5]);
    snprintf(tData, sizeof tData, "mppt/%s/data", id); snprintf(tAda, sizeof tAda, "mppt/%s/ada", id);
    auto baca = [&](const char *k, char *b, size_t n, const char *bawaan) { if (!p.isKey(k) || !p.getString(k, b, n)) strlcpy(b, bawaan, n); };
    baca("ssid", j.ssid, sizeof j.ssid, ""); baca("sandi", j.sandi, sizeof j.sandi, ""); baca("apnama", j.apnama, sizeof j.apnama, "MPPT-2PCB"); baca("apsandi", j.apsandi, sizeof j.apsandi, "");
    baca("kunci", j.kunci, sizeof j.kunci, ""); baca("mqhost", j.host, sizeof j.host, "homeassistant.local"); baca("mquser", j.pengguna, sizeof j.pengguna, ""); baca("mqsandi", j.psandi, sizeof j.psandi, "");
    j.router = p.getBool("router", false); j.ha = p.getBool("ha", false); j.port = p.getUShort("mqport", 1883);
    WiFi.persistent(false); WiFi.setAutoReconnect(false); WiFi.setHostname("mppt"); WiFi.mode(WIFI_AP);
    if (strlen(j.apsandi) < 8) { snprintf(j.apsandi, sizeof j.apsandi, "%08u", (unsigned)(esp_random() % 100000000u)); p.putString("apsandi", j.apsandi); }   // acak per alat, tampil di OLED
    wifiPasang();
    static const char *kepala[] = {"X-Sandi"}; web.collectHeaders(kepala, 1);
    web.on("/", HTTP_GET, [] { web.sendHeader("Content-Encoding", "gzip"); web.sendHeader("Cache-Control", "no-cache"); web.send_P(200, "text/html; charset=utf-8", (const char *)HALAMAN, sizeof HALAMAN); });
    web.on("/api/data", HTTP_GET, webData); web.on("/api/riwayat", HTTP_GET, webRiwayat);
    web.on("/api/perintah", HTTP_POST, webPerintah); web.on("/api/jaringan", HTTP_POST, webJaringan); web.on("/api/ha", HTTP_POST, webHa);
    web.onNotFound([] { web.send(404, "text/plain", "tidak ada"); }); web.begin();
    char s[44]; snprintf(s, sizeof s, "Alat menyala (reset %d)", (int)esp_reset_reason()); catat(s);
}
static void urusKejadian(const Laporan &l) {       // nama status berupa teks tetap, jadi cukup membandingkan penunjuk
    static const char *st = "", *th = "", *sb = ""; static bool sapu = false; char s[44];
    if (l.status != st || (l.tahap != th && !strcmp(l.status, "ISI"))) {
        if (strcmp(l.status, "ISI")) snprintf(s, sizeof s, "%s %s", l.status, l.sebab[0] == '-' ? "" : l.sebab); else snprintf(s, sizeof s, "Mengisi, tahap %s", l.tahap);
        catat(s);
    } else if (l.sebab != sb && l.sebab[0] != '-') catat(l.sebab);
    if (sapu && !l.sapu && !strcmp(l.status, "ISI")) { snprintf(s, sizeof s, "Sapuan MPPT selesai, panel %.1f V", l.vpv); catat(s); }
    st = l.status; th = l.tahap; sb = l.sebab; sapu = l.sapu;
}
void jaringanUrus() {
    static uint32_t t = 0;
    if (millis() - t >= 200) { t = millis(); Laporan l; isiLaporan(l); urusKejadian(l); if (l.sensor) riwayat.tambah(detik(), l.vbat, l.ibat, l.vpv, l.duty / 20.48f, l.suhu, l.suhuOk); }
    urusWifi(); web.handleClient(); urusMqtt();
}
void jaringanSendiri() { mqLepas(); j.router = false; simpanJar(); tGanti = millis() | 1; }
void jaringanHapusSandi() { j.kunci[0] = 0; simpanJar(); }
void jaringanBaris(char b[4][24]) {
    bool r = diRouter();
    snprintf(b[0], 24, "%s", r ? "WIFI ROUTER" : apNyala ? "WIFI ALAT" : "MENCARI ROUTER"); snprintf(b[1], 24, "%s", r || !apNyala ? j.ssid : j.apnama);
    snprintf(b[2], 24, r || !apNyala ? "http://mppt.local" : "Sandi %s", j.apsandi); snprintf(b[3], 24, "%s", (r ? WiFi.localIP() : WiFi.softAPIP()).toString().c_str());
}
