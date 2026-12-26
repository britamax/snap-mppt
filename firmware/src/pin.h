// Pin ESP32-C3 SuperMini, sesuai netlist kerja/target.py + perubahan 2026-12-24 (ALE ke GPIO8).
#pragma once
#include <stdint.h>
constexpr uint8_t PIN_PV    = 0;   // ADC1_CH0, pembagi 470k/10k
constexpr uint8_t PIN_AUX   = 1;   // cadangan, keluar di J9 PCB daya
constexpr uint8_t PIN_PWM   = 3;   // IN IR2104
constexpr uint8_t PIN_SD    = 4;   // SD IR2104, rendah = kedua MOSFET mati
constexpr uint8_t PIN_PV_ON = 5;   // gate Q3 (penahan arus balik), aktif tinggi
constexpr uint8_t PIN_SDA   = 6;
constexpr uint8_t PIN_SCL   = 7;
constexpr uint8_t PIN_ALE   = 8;   // ALERT INA226, aktif rendah (LED papan ikut menyala)
constexpr uint8_t PIN_SUHU  = 10;  // DS18B20
constexpr uint8_t PIN_TOMBOL= 20;  // ke GND, pull-up 10k
constexpr uint8_t PIN_KIPAS = 21;  // aktif tinggi; bisa menyala sesaat saat boot
// GPIO2 dan GPIO9 = pin boot, jangan dipakai.
