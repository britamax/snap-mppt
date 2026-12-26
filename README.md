# SnapMPPT

**Solar charge controller MPPT dengan satu papan yang bisa dipatahkan jadi dua: PCB daya dan controller yang juga berfungsi sebagai watt meter DC.**

*A low-cost, single-layer, through-hole MPPT buck charger on one snap-apart board, with an ESP32-C3 controller that also works as a standalone DC watt meter.*

![Tampilan 3D SnapMPPT](dokumen/3D-Gabungan-v1.png)

> [!WARNING]
> **Belum pernah dicetak dan belum diuji di alat nyata.** Yang sudah diperiksa baru berkas desain, build firmware, dan simulasi. Semua angka listrik di sini adalah hitungan. Jangan dipakai tanpa pengawasan, MCB DC, dan sekring baterai.

## Kenapa dibuat
- **Murah:** PCB 1 lapis dengan komponen kaki tembus, tanpa SMD lepasan.
- **Controller bisa dipakai ulang:** patahkan papannya, lalu pakai sebagai watt meter DC atau untuk riset lain.
- **Terbuka untuk dicoba:** posisi PWM dan data pengisian tampil di web.

## Spesifikasi rancangan
| Bagian | Isi |
|---|---|
| Ukuran papan | 92,4 x 181,5 mm, 1 lapis tembaga bawah, 29 kawat jumper |
| Topologi | Buck sinkron, 2 MOSFET utama IRFB4115 + 1 MOSFET sisi negatif panel |
| Driver | IR2104 + penguat SS8050/SS8550 |
| Pengendali | ESP32-C3 |
| Pengukur | INA226 dengan shunt R001 di sisi negatif baterai |
| Catu | Modul step down 120 V ke 12 V, dan XL7015 ke 5 V |
| Baterai | LiFePO4 atau AGM, sistem 12/24/48 V (setelan firmware) |
| Batas arus isi (hitungan) | 10 A dengan 1 elko masukan, 20 A dengan 2, 30 A dengan 3 |

## Isi repositori
| Folder | Isi |
|---|---|
| [`dokumen/`](dokumen) | Skematik, layout, dan tampilan 3D (unduh berkas HTML lalu buka di browser) |
| [`gerber/`](gerber) | Berkas untuk pabrik PCB dan gambar pratinjau |
| [`MPPT Gabungan/`](MPPT%20Gabungan) | Proyek sumber EasyEDA Pro |
| [`firmware/`](firmware) | Program ESP32-C3 (PlatformIO), halaman web, dan pengujian |

## Kabel yang wajib dipasang
1. **J4 ke J101:** kabel tebal, tetap wajib walau papan tidak dipatahkan.
2. **Negatif baterai ke J102**, jangan ke J4. Kalau salah, arus tidak terbaca.
3. **Positif baterai ke J3**, panel ke J1/J2, induktor ke J5/J6.

SOLAR- bukan GND. Jangan menyambungkan keduanya.

Setelah papan dipatahkan, tambahkan kabel J7 ke J106, J9 kaki 3 ke J103 kaki 2, dan J3 ke J103 kaki 1.

## Mencetak PCB
- Pakai [`Gerber-Gabungan-v1.zip`](gerber/Gerber-Gabungan-v1.zip): FR4 1 lapis, 1,6 mm. Catatan untuk pabrik ada di dalam ZIP.
- Jalur daya sengaja tanpa solder mask. Tebalkan dengan timah atau kawat.
- Cocokkan dulu komponen asli dengan cetakan kertas skala 1:1.

## Firmware
```
cd firmware
pio run -e c3 -t upload
```
Fiturnya: pengisian MPPT, halaman web di jaringan lokal, OLED, dan MQTT discovery untuk Home Assistant. Saat pertama menyala, alat hanya bekerja sebagai watt meter. Selengkapnya di [`firmware/README.md`](firmware/README.md).

## Status
- [x] Skematik, layout, dan Gerber v1 (DRC tanpa galat, netlist cocok)
- [x] Firmware v0.3.0 (build berhasil, 33 uji di PC lolos)
- [ ] Cetak PCB
- [ ] Uji controller sebagai watt meter
- [ ] Uji PCB daya dengan arus kecil
- [ ] Uji suhu dan arus penuh

## Rujukan
Terinspirasi dari proyek **Fugu MPPT** (DIY 1kW Open Source MPPT Solar Charge Controller) dan [**Fugu2**](https://github.com/fl4p/Fugu2). Tidak ada berkas dari kedua proyek itu di repositori ini.
