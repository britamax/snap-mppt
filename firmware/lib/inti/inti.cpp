#include "inti.h"
#include <math.h>

static float jepit(float x, float a, float z) { return x < a ? a : x > z ? z : x; }

Batas batasUntuk(uint8_t sistem, Jenis j) {
    float f = sistem / 12.0f;
    if (j == Jenis::LFP) return {14.2f * f, 13.5f * f, 13.2f * f, 14.8f * f, 10.0f * f};
    return {14.4f * f, 13.6f * f, 12.8f * f, 15.2f * f, 9.5f * f};
}
bool konfigSah(const Konfig &k) {
    return (k.sistem == 12 || k.sistem == 24 || k.sistem == 48) && k.iMaks >= 1.0f && k.iMaks <= I_MUTLAK
        && (k.jenis == Jenis::LFP || k.jenis == Jenis::AGM);
}
const char *nama(Status s) { static const char *n[] = {"METER", "TUNGGU", "ISI", "JEDA", "KUNCI"}; return n[(int)s]; }
const char *nama(Tahap t)  { static const char *n[] = {"BULK", "ABSORPSI", "FLOAT"}; return n[(int)t]; }
const char *nama(Sebab s)  {
    static const char *n[] = {"-", "SENSOR", "ALARM OV", "V LEBIH", "I LEBIH", "PV LEBIH", "PANAS", "ALE PUTUS", "ARUS BALIK", "ARUS KECIL"};
    return n[(int)s];
}

void Pengisi::atur(const Konfig &baru) {
    k = baru; b = batasUntuk(k.sistem, k.jenis);
    duty = 0; pvOn = false; lim = false; tSiap = tJeda = 0; nGangguan = 0; tGangguan = 0;
    th = Tahap::BULK; tAbsorpsi = tEkor = tUlang = 0; vT = b.absorpsi; sb = Sebab::TIDAK_ADA;
    st = (k.isi && konfigSah(k)) ? Status::TUNGGU : Status::METER;
}
void Pengisi::bukaKunci() { if (st == Status::KUNCI || st == Status::JEDA) atur(k); }

void Pengisi::hentikan(Sebab s, float jeda) { sb = s; duty = 0; pvOn = false; lim = false; tJeda = jeda; tSiap = 0; st = Status::JEDA; }
void Pengisi::gangguan(Sebab s) {
    hentikan(s, 10.0f);
    if (++nGangguan >= 5) st = Status::KUNCI;     // 5 gangguan dalam 10 menit: tunggu pengguna
}
void Pengisi::mpptUlang() { nJendela = nRata = 0; jumlahP = 0; pLama = -1; arah = 1; }

// Sesudah duty berubah, elko masukan perlu waktu C V^2 / 2P untuk tenang. Selama itu energi elko ikut terbaca sebagai
// daya panel; di sinar lemah P&O jadi tertipu dan melenceng. Tunggu 3 kali waktu itu, 20 ms sampai 1 detik.
int Pengisi::langkahTenang() const {
    float C = k.iMaks <= 10 ? 1e-3f : k.iMaks <= 20 ? 2e-3f : 3e-3f;      // jumlah elko mengikuti batas arus (BACA-DULU)
    return (int)jepit(1.5f * C * vP * vP / fmaxf(vF * iF, 1) / DT, 10, 500);
}

// Sapuan: turun ke dekat Voc, lalu duty naik pelan sampai batas sambil mencatat daya terbesar.
// Perlu karena panel yang sebagian teduh punya beberapa puncak daya; P&O hanya menemukan yang terdekat.
void Pengisi::mulaiSapu(float vbat) {
    sapu = true; pulang = false; tSapu = 0; pBaik = 0; nTahan = 25;
    duty = dBaik = jepit(0.8f * PWM_PENUH * vbat / vAwal, PWM_MIN, PWM_MAKS);
    nDioda = 10;                                                 // duty melompat turun: jangan beri jalan arus balik
}

// Kapan MOSFET bawah harus mati. Terlambat = arus baterai berbalik ke panel. Terlalu awal = dioda badan yang
// meneruskan, hanya sedikit lebih panas. Jadi dipakai yang terpendek dari dua hitungan:
//   tegangan: tBawah = tAtas * (Vpv/Vbat - 1)            (cara Fugu2, tidak bergantung L, peka galat Vpv)
//   arus    : tBawah * (tAtas + tBawah) = 2 I L T / Vbat (tidak bergantung Vpv, memakai L yang sengaja kecil)
uint16_t Pengisi::akhirBawah(const Masukan &m) {
    if (nDioda) { nDioda--; return (uint16_t)(duty + 0.5f) + BAWAH_MIN; }
    float vb = fmaxf(m.vbat, 1), atas = fmaxf(duty - TUNDA_ATAS, 0), sisa = PWM_PENUH - duty;
    float i = fmaxf(fminf(m.ibat, iF), 0), c = 2 * i * L_HITUNG * PWM_PENUH / (vb * TIK);
    if (c > 1.3f * sisa * PWM_PENUH) return PWM_PENUH;           // arus jauh di atas riak: pasti tidak menyentuh nol
    float bArus = (sqrtf(atas * atas + 4 * c) - atas) / 2, bTeg = atas * (m.vpv / vb - 1);
    float b = jepit(fminf(bArus, bTeg) * 0.97f, BAWAH_MIN, sisa);
    return (uint16_t)fminf(duty + b + 0.5f, PWM_PENUH);
}

void Pengisi::mulai(const Masukan &m) {
    // Mulai di bawah titik imbang: aman karena MOSFET bawah dibatasi akhirBawah(). Langsung menyapu.
    vAwal = vP = m.vpv; mulaiSapu(m.vbat);
    vF = m.vbat; iF = 0; lim = false; pvOn = false; tKecil = tLepas = tJalan = 0;
    nOV = nOC = nPV = nBalik = 0; mpptUlang(); sb = Sebab::TIDAK_ADA; st = Status::JALAN;
}

void Pengisi::aturTahap(bool jalan) {
    if (th == Tahap::BULK && jalan && vF >= b.absorpsi * 0.995f) { th = Tahap::ABSORPSI; tAbsorpsi = tEkor = 0; }
    if (th == Tahap::ABSORPSI && jalan) {
        tAbsorpsi += DT;
        tEkor = (vF >= b.absorpsi * 0.99f && iF < 0.05f * k.iMaks) ? tEkor + DT : 0;
        if (tEkor > 60 || tAbsorpsi > (k.jenis == Jenis::LFP ? 3600 : 7200)) { th = Tahap::FLOAT; tUlang = 0; }
    }
    if (th != Tahap::BULK) {
        tUlang = vF < b.ulang ? tUlang + DT : 0;
        if (tUlang > 60) { th = Tahap::BULK; tUlang = 0; }
    }
    vT = th == Tahap::FLOAT ? b.floatV : b.absorpsi;
}

void Pengisi::kendali() {
    tSapu += DT;
    if (vF > vT || iF > iL) { lim = true; sapu = false; tLepas = 0; }
    if (lim) {                                                   // CC / CV
        float eV = (vT - vF) / vT * 0.05f, eI = (iL - iF) / iL * (iF > iL ? 0.006f : 0.003f);
        float e = jepit(eV < eI ? eV : eI, -0.01f, 0.0005f);
        duty *= 1 + e;
        tLepas = (vF < vT * 0.995f && iF < iL * 0.96f) ? tLepas + DT : 0;
        if (tLepas > 0.1f) { lim = false; mpptUlang(); }
    } else if (sapu) {
        if (nTahan) nTahan--;                                    // tunggu elko panel naik dan arus lama hilang dari filter
        else {
            float p = vF * iF; if (!pulang && p > pBaik) { pBaik = p; dBaik = duty; }
            if (duty >= PWM_MAKS) pulang = true;
            if (!pulang) duty *= 1 + 0.002f * jepit(20.0f / langkahTenang(), 0.2f, 1);   // sinar lemah: menyapu lebih pelan
            else if ((duty *= 0.99f) <= dBaik) { duty = dBaik; sapu = false; mpptUlang(); }   // kembali bertahap supaya tidak melonjak
        }
    } else if (tSapu > JEDA_SAPU) { mulaiSapu(vF);
    } else if (++nJendela > langkahTenang()) {                   // tunggu tenang, lalu rata-rata 20-200 ms
        jumlahP += vF * iF; nRata++;
        if (nRata >= jepit(langkahTenang() / 4.0f, 10, 100)) {   // sinar lemah: derau sensor sebesar beda daya, rata-rata lebih lama
            float p = jumlahP / nRata;
            if (pLama >= 0 && p < pLama) arah = -arah;
            pLama = p; duty += arah * fmaxf(1.0f, duty * 0.006f * jepit(langkahTenang() / 40.0f, 1, 3));   // jarang melangkah, jadi langkahnya lebih besar
            nJendela = nRata = 0; jumlahP = 0;
        }
    }
    duty = jepit(duty, PWM_MIN, PWM_MAKS);
}

Keluaran Pengisi::langkah(const Masukan &m) {
    if (nGangguan && st != Status::KUNCI && (tGangguan += DT) > 600) { nGangguan = 0; tGangguan = 0; }
    if (st == Status::METER || st == Status::KUNCI) return mati();
    vP += (m.vpv - vP) * 0.3f; vF += (m.vbat - vF) * 0.3f; iF += (m.ibat - iF) * 0.3f;

    if (st == Status::JEDA) {
        aturTahap(false);
        if ((tJeda -= DT) <= 0) st = Status::TUNGGU;
        return mati();
    }
    if (st == Status::TUNGGU) {
        aturTahap(false);
        // Malam: PV terbaca kira-kira tegangan baterai (dioda badan Q1), jadi syaratnya selisih.
        bool siap = m.sensorOk && m.vbat > b.min && m.vbat < b.lebih && vF < vT * 0.995f
                 && m.vpv > m.vbat * 1.08f + 2.0f && m.vpv < VPV_MAKS && !(m.suhuOk && m.suhu > 70);
        tSiap = siap ? tSiap + DT : 0;
        if (tSiap < 3.0f) return mati();
        tSiap = 0; mulai(m);
        return nyala(m);
    }

    // ---- JALAN: proteksi memakai nilai mentah
    nOV    = m.vbat > b.lebih ? nOV + 1 : 0;
    nOC    = m.ibat > k.iMaks * 1.25f + 2.0f ? nOC + 1 : 0;
    nPV    = m.vpv > VPV_MAKS ? nPV + 1 : 0;
    nBalik = m.ibat < -0.5f ? nBalik + 1 : 0;
    if (!m.sensorOk)               { gangguan(Sebab::SENSOR);         return mati(); }
    if (m.alarm)                   { gangguan(Sebab::ALARM_OV);       return mati(); }
    if (nOV >= 2)                  { gangguan(Sebab::TEGANGAN_LEBIH); return mati(); }
    if (nOC >= 3)                  { gangguan(Sebab::ARUS_LEBIH);     return mati(); }
    if (nPV >= 5)                  { gangguan(Sebab::PANEL_LEBIH);    return mati(); }
    if (m.suhuOk && m.suhu > 85)   { gangguan(Sebab::PANAS);          return mati(); }
    if (nBalik >= 5)               { hentikan(Sebab::ARUS_BALIK, 10); return mati(); }
    tJalan += DT;
    tKecil = (iF < 0.1f && tJalan > 2.0f) ? tKecil + DT : 0;
    if (tKecil > 3.0f)             { hentikan(Sebab::ARUS_KECIL, 30); return mati(); }

    // Tanpa sensor suhu arus dibatasi 30%. Di atas 65 C diturunkan bertahap.
    iL = k.iMaks * (m.suhuOk ? jepit((85 - m.suhu) / 20, 0.1f, 1.0f) : 0.3f);
    aturTahap(true);
    if (m.ibat > iL * 1.15f + 0.3f) {                            // sinar melonjak: potong cepat dari nilai mentah
        duty = jepit(duty * 0.96f, PWM_MIN, PWM_MAKS); lim = true; sapu = false; tLepas = 0;
    } else kendali();
    pvOn = pvOn ? iF > 0.5f : iF > 1.0f;
    return nyala(m);
}
