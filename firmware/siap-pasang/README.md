# Firmware siap pasang (tanpa PlatformIO)

`SnapMPPT-v0.3.0-esp32c3.bin` untuk **ESP32-C3 dengan flash 4 MB**. Satu berkas ini sudah lengkap dan dipasang mulai alamat **`0x0`**.

> [!WARNING]
> **Belum pernah dicoba di ESP32-C3 asli.** Yang sudah diperiksa: build berhasil dan isi berkasnya cocok. Pasang lewat USB saja dulu, tanpa panel dan tanpa baterai.

## Lewat browser
1. Sambungkan ESP32-C3 ke komputer dengan kabel USB data.
2. Buka <https://espressif.github.io/esptool-js/> di Chrome atau Edge.
3. Pilih kecepatan 115200, tekan **Connect**, lalu pilih port ESP32-C3.
4. Isi **Flash Address** dengan `0x0`, pilih berkas `.bin`, lalu tekan **Program**.
5. Tekan tombol RESET di papan setelah selesai.

Port tidak muncul? Tahan tombol BOOT, tekan RESET sebentar, lalu lepaskan BOOT.

## Lewat perintah
```
pip install esptool
esptool --chip esp32c3 write_flash 0x0 SnapMPPT-v0.3.0-esp32c3.bin
```

## Perlu diketahui
- Memasang berkas ini **menghapus setelan yang tersimpan** di alat (WiFi, jenis aki, kalibrasi).
- Setelah dipasang, alat hanya bekerja sebagai watt meter sampai pengisian diaktifkan. Lihat [cara pakainya](../README.md).

SHA-256: `89dd8ceec9274bd6ae9ca16e51e33fa7022daec2420af69a041ca2476eabe21d`
