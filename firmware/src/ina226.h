// INA226 minimal: shunt 1 mohm (R001), alarm tegangan lebih (BOL) dengan latch.
#pragma once
#include <Arduino.h>
#include <Wire.h>
class Ina226 {
    static constexpr uint8_t AL = 0x40;
    static constexpr uint16_t KONF = 0x4000 | (0 << 9) | (1 << 6) | (2 << 3) | 7;  // rata 1x, bus 204 us, shunt 332 us, terus-menerus
    static constexpr uint16_t MASK = 0x2001;                                        // BOL + latch, aktif rendah
    uint16_t batas = 0x7FFF;
public:
    bool tulis(uint8_t r, uint16_t v) {
        Wire.beginTransmission(AL); Wire.write(r); Wire.write(v >> 8); Wire.write(v & 255);
        return Wire.endTransmission() == 0;
    }
    bool baca(uint8_t r, uint16_t &v) {
        Wire.beginTransmission(AL); Wire.write(r);
        if (Wire.endTransmission(false) != 0) return false;
        if (Wire.requestFrom(AL, (uint8_t)2) != 2) return false;
        v = Wire.read() << 8; v |= Wire.read(); return true;
    }
    bool mulai() { uint16_t id; return baca(0xFE, id) && id == 0x5449 && tulis(0, KONF) && pasangAlarm(batas); }
    bool pasangAlarm(uint16_t lsb) { batas = lsb; return tulis(7, lsb) && tulis(6, MASK) && bersih(); }
    bool bersih() { uint16_t x; return baca(6, x); }                                // membaca Mask/Enable melepas latch
    // false bila chip sempat mati dan kehilangan setelan (alarm ikut hilang)
    bool setelanUtuh() { uint16_t a, c, d; return baca(0, a) && baca(6, c) && baca(7, d) && a == KONF && (c & 0xFC03) == MASK && d == batas; }
    bool ukur(float &voltBus, float &ampere) {
        uint16_t s, b; if (!baca(1, s) || !baca(2, b)) return false;
        ampere = (int16_t)s * 0.0025f; voltBus = b * 0.00125f; return true;        // 2,5 uV / 1 mohm; 1,25 mV
    }
};
