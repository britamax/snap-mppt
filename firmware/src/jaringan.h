// WiFi (router atau berdiri sendiri), halaman web, dan MQTT untuk Home Assistant. Semua dipanggil dari loop().
#pragma once
#include <Arduino.h>
#include <Preferences.h>
#include "laporan.h"
void jaringanMulai(Preferences &p);
void jaringanUrus();
void jaringanSendiri();                              // perintah serial wifiap
void jaringanHapusSandi();                           // perintah serial hapussandi
void jaringanBaris(char b[4][24]);                   // teks halaman WiFi di OLED
// Disediakan main.cpp
void   isiLaporan(Laporan &l);
String jalankan(String s);                           // satu pintu perintah untuk serial dan web
