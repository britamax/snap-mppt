// Logika pengisian MPPT murni (tanpa Arduino) supaya bisa diuji di PC.
#pragma once
#include <stdint.h>

constexpr float    DT        = 0.002f;    // periode langkah kendali, detik
constexpr uint16_t PWM_PENUH = 2048;      // 11 bit
constexpr uint16_t PWM_MAKS  = 1884;      // 92%: sisa 2 us untuk MOSFET bawah mengisi bootstrap
constexpr uint16_t PWM_MIN   = 60;
constexpr uint16_t BAWAH_MIN = 160;       // jendela terpendek MOSFET bawah, 2 us (bootstrap)
constexpr float    TUNDA_ATAS = 42;       // IR2104: MOSFET atas menyala 0,53 us lebih pendek dari IN (ton 680 - toff 150 ns)
constexpr float    TIK       = 1.0f / 39000 / PWM_PENUH;  // satu hitungan PWM, detik
constexpr float    L_HITUNG  = 42e-6f;    // L1 60 uH dikurangi 30%: salah hitung jatuh ke arah aman (mati lebih awal)
constexpr float    JEDA_SAPU = 1800;      // sapuan MPPT ulang, detik
constexpr float    VPV_MAKS  = 110.0f;    // panel dibatasi Voc 100 V
constexpr float    I_MUTLAK  = 30.0f;

enum class Jenis : uint8_t { LFP = 0, AGM = 1 };
enum class Status : uint8_t { METER, TUNGGU, JALAN, JEDA, KUNCI };
enum class Tahap : uint8_t { BULK, ABSORPSI, FLOAT };
enum class Sebab : uint8_t { TIDAK_ADA, SENSOR, ALARM_OV, TEGANGAN_LEBIH, ARUS_LEBIH, PANEL_LEBIH, PANAS, ALE_PUTUS, ARUS_BALIK, ARUS_KECIL };

struct Konfig { uint8_t sistem = 0; Jenis jenis = Jenis::LFP; float iMaks = 5.0f; bool isi = false; };
struct Batas  { float absorpsi, floatV, ulang, lebih, min; };
struct Masukan { float vbat, ibat, vpv, suhu; bool suhuOk, sensorOk, alarm; };
// SD tinggi dari hitungan 0 sampai akhirSD tiap periode. PWM_PENUH = tinggi terus.
// MOSFET atas menyala selama IN (duty), MOSFET bawah dari duty sampai akhirSD, sisanya dioda badan.
struct Keluaran { bool sd; bool pvOn; uint16_t duty; uint16_t akhirSD; };

Batas batasUntuk(uint8_t sistem, Jenis j);
bool  konfigSah(const Konfig &k);
const char *nama(Status), *nama(Tahap), *nama(Sebab);

class Pengisi {
public:
    void atur(const Konfig &k);              // selalu menghentikan pengisian dulu
    Keluaran langkah(const Masukan &m);      // panggil tiap DT
    void gagalMulai(Sebab s) { gangguan(s); }// uji alarm gagal sebelum driver dinyalakan
    void bukaKunci();
    Status status() const { return st; }
    Tahap  tahap()  const { return th; }
    Sebab  sebab()  const { return sb; }
    float  target() const { return vT; }
    float  batasArus() const { return iL; }
    bool   terbatas() const { return lim; }
    bool   menyapu() const { return sapu; }
private:
    void hentikan(Sebab s, float jeda);
    void gangguan(Sebab s);
    void mulai(const Masukan &m);
    void kendali();
    void aturTahap(bool jalan);
    void mpptUlang();
    int  langkahTenang() const;
    void mulaiSapu(float vbat);
    uint16_t akhirBawah(const Masukan &m);
    Keluaran nyala(const Masukan &m) { return {true, pvOn, (uint16_t)(duty + 0.5f), akhirBawah(m)}; }
    Keluaran mati() const { return {false, false, 0, 0}; }

    Konfig k; Batas b{};
    Status st = Status::METER; Tahap th = Tahap::BULK; Sebab sb = Sebab::TIDAK_ADA;
    float duty = 0, vP = 0, vF = 0, iF = 0, vT = 0, iL = 0;
    float tStatus = 0, tJeda = 0, tSiap = 0, tKecil = 0, tLepas = 0, tJalan = 0;
    float tAbsorpsi = 0, tEkor = 0, tUlang = 0, tGangguan = 0;
    uint8_t nGangguan = 0, nOV = 0, nOC = 0, nPV = 0, nBalik = 0;
    bool lim = false, pvOn = false;
    // sapuan seluruh rentang
    bool sapu = false, pulang = false; float tSapu = 0, pBaik = 0, dBaik = 0, vAwal = 0; uint8_t nTahan = 0, nDioda = 0;
    // perturb and observe
    int16_t nJendela = 0, nRata = 0; float jumlahP = 0, pLama = -1; int8_t arah = 1;
};
