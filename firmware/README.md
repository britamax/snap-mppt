# Firmware SnapMPPT v0.3.0

Status: berhasil di-build untuk ESP32-C3, 33 uji di PC lolos (27 inti, 6 laporan). **Belum pernah dijalankan di alat nyata.**

## Isi
- `src/pin.h` peta pin. `src/ina226.h` sensor dan alarm. `src/main.cpp` tugas kendali 2 ms, layar, tombol, serial.
- `src/jaringan.cpp` WiFi, web, MQTT. `src/halaman.h` dibuat otomatis dari `web/sumber` tiap build; jangan disunting.
- `lib/inti/` logika pengisian murni, ditambah `laporan` (riwayat 48 jam, JSON, pesan Home Assistant). `test/test_laporan/` ujinya.
- `test/test_inti/` simulasi panel, elko, buck, baterai.
- Butuh rangkaian baru: ALE ke GPIO8, D5 1N5819 (anoda DRV_SD, katoda ALE), R7 1k, C4 10nF. Tanpa sambungan ALE pengisian ditolak (`ALE PUTUS`).

## Cara pakai
- Pasang tanpa PlatformIO: lihat [`siap-pasang/`](siap-pasang).
- Build dan unggah: `pio run -e c3 -t upload`. Pio ada di `%USERPROFILE%\.platformio\penv\Scripts\pio.exe`.
- Uji: tambahkan `%USERPROFILE%\.platformio\packages\toolchain-gccmingw32\bin` ke PATH, lalu `pio test -e native -vv`.
- Uji lebih cepat: jalankan `.pio/build/native/program.exe <sisa> <bagi>` (mis. `0 8` sampai `7 8`) bersamaan.
- Mencoba halaman web tanpa alat: `python web/alat_tiruan.py`, buka `http://localhost:8099`.
- Awal: hanya watt meter. Pengisian baru jalan setelah `aki 12|24|48`, `jenis lfp|agm`, `arus <A>`, `isi 1` lewat web atau serial USB (perintahnya sama).
- Batas `arus`: 10 A untuk 1 elko masukan, 20 A untuk 2, 30 A untuk 3. Bawaan 5 A.
- Tombol: pendek = ganti halaman; tahan 3 detik = nyala/matikan pengisian, atau buka kunci.
- Layar: OLED I2C 128x64 SSD1306 atau SH1106, alamat 0x3C/0x3D, dikenali otomatis saat menyala. Bila gambar bergeser atau bergaris di tepi: `layar sh` atau `layar ssd` (tersimpan), `layar auto` untuk kembali. LCD karakter 16x2/20x4 belum didukung; modulnya sering menarik I2C ke 5 V, jangan langsung ke ESP32-C3.
- **Arah arus (v0.2.2):** sesuai layout gabungan, J4 (P-) ke J101 dan negatif baterai ke J102. Chip membaca arus isi negatif; dibalik satu kali lewat `ARAH_ARUS` di `main.cpp`, sebelum `nol` dikurangi. Di layar dan serial: positif = mengisi. Papan dengan kabel lama (terbalik) akan berhenti dengan gangguan arus balik.
- Bila controller dicatu 12 V PCB daya, konsumsinya ikut terbaca sebagai arus isi kecil (tidak dikoreksi). Lakukan `nol` saat controller dicatu baterai atau USB saja.
- Kalibrasi saat pengisian mati: `nol`, `kalv`, `kali`, `kalpv`.

## Web dan Home Assistant (v0.3.0)
- Pertama menyala: alat membuka WiFi sendiri `MPPT-2PCB`. Sandinya acak per alat, tampil di OLED (tekan tombol sampai halaman WiFi) dan di `status` serial. Buka `http://192.168.4.1`.
- Lewat router: isi di halaman, lalu buka `http://mppt.local` atau alamat di OLED. Router hilang sekitar 45 detik: WiFi alat menyala lagi, dan router dicoba terus selama tidak ada HP di WiFi alat.
- Darurat lewat serial: `wifiap` (kembali berdiri sendiri), `hapussandi` (menghapus sandi setelan).
- Melihat data bebas; mengubah setelan butuh sandi bila sudah dipasang. Tanpa HTTPS, jadi jangan dibuka ke internet.
- Grafik: rata-rata 5 menit, 48 jam, di RAM (hilang bila listrik putus). Alat tidak punya jam; browser yang menghitung jamnya.
- Home Assistant: MQTT discovery, 18 data, hanya baca, tiap 5 detik. Butuh broker MQTT dan mode router. Topik `mppt/<id>/data`.
- Tugas kendali kini berprioritas 19, di atas lalu lintas jaringan (18); hanya driver radio (23) yang lebih tinggi. Daya pancar 8,5 dBm.
- `web/rancangan-a.html` dan `rancangan-b.html` = rancangan awal; yang dipakai B.

## Tegangan (sistem 12 V; 24 V kali 2, 48 V kali 4)
| | Absorpsi | Float | Bulk lagi | Batas lebih | Minimal |
|---|---|---|---|---|---|
| LFP | 14,2 | 13,5 | 13,2 | 14,8 | 10,0 |
| AGM | 14,4 | 13,6 | 12,8 | 15,2 | 9,5 |

Cocokkan dengan lembar data baterai/BMS. Alarm INA226 = batas lebih + 3%.

## Aturan yang tidak boleh dilanggar
- Mati: SD rendah dulu, baru PWM. IN rendah + SD tinggi = MOSFET bawah menyala terus.
- SD digerakkan PWM (LEDC kanal 1). `digitalWrite(PIN_SD, LOW)` TIDAK mematikannya; selalu pakai `sdMati()`.
- Jangan menambah kapasitor di jalur SD (DRV_SD / SD_IN).
- Duty maks 92% (bootstrap). PV_ON menyala di atas 1 A, mati di bawah 0,5 A.
- 5 gangguan dalam 10 menit = KUNCI sampai dibuka pengguna.

## Cara kerja sejak v0.2.0
- **MOSFET bawah mati lebih awal** (ide Fugu2, kode sendiri): IN dan SD naik bersama, SD turun saat arus induktor hampir nol. Waktunya = yang terpendek dari hitungan tegangan dan hitungan arus (`akhirBawah()`). Arus besar: SD tinggi terus. Memakai L1 60 uH; bila L1 diganti, ubah `L_HITUNG` (L x 0,7).
- **Sapuan MPPT** saat mulai dan tiap 30 menit: mencari puncak daya terbesar bila panel sebagian teduh. Dibatalkan bila batas arus/tegangan tercapai.
- **Waktu tunggu MPPT mengikuti sinar** (20 ms sampai 1 s) dan jumlah elko, yang ditebak dari setelan `arus`.
- Acuan ide: Fugu1 V1.1 dan Fugu2 (Apache-2.0). Hanya dibaca, tidak ada kode yang disalin.

## Urutan uji pertama
1. Controller saja (USB): `status`, `log 1`, OLED, tombol, suhu. Catat `siklus maks` (harus jauh di bawah 2000 us).
2. Kalibrasi dengan multimeter.
3. PCB daya tanpa panel: PWM dan SD diperiksa osiloskop; SD harus rendah saat boot dan reset.
   Saat arus kecil: SD naik bersama IN dan turun sebelum periode habis. Ukur tepi SD di kaki 3 IR2104 (simulasi aman sampai terlambat 0,9 us).
   Uji alarm: hubungkan ALE ke GND sesaat selagi mengisi; SD harus langsung rendah dan tetap rendah.
4. Catu daya berbatas arus sebagai panel (mis. 25 V, 1 A) ke aki 12 V bersekering, `arus 2`.
5. Baru panel asli, arus dinaikkan bertahap sambil mengukur suhu.

## Belum ada / belum pasti
- Panel dicabut seketika selagi mengisi: arus induktor berbalik sesaat (simulasi -3 A di 12 V, -5 A di 48 V), berhenti dalam sekitar 4 ms.
- Tidak ada sensor suhu baterai (LFP jangan diisi di bawah 0 C).
- Sinar melonjak SEKETIKA dari 15% ke 100%: simulasi memberi puncak 37 A sesaat pada batas 10 A (naik dalam 0,3 s: sekitar 13 A). Cek arus jenuh induktor.
- Pull-up ALE di modul INA226 belum diukur; firmware juga memakai pull-up internal.
- Pengenalan jenis OLED belum dicoba dengan layar asli.
- **WiFi, web, dan MQTT belum pernah dijalankan di ESP32 asli** (halaman diuji dengan alat tiruan, JSON diuji di PC). ESP32-C3 hanya 1 core: ukur `Siklus maks` dan `Jarak siklus maks` di web saat mengisi dan WiFi sibuk. Jarak wajar mendekati 2000 us; penulisan flash (simpan setelan) bisa menahannya sesaat.
