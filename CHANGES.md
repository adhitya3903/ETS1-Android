# Daftar perubahan (gabungan v1 sampai v7)

Belum di-build atau dites di HP.

## File yang diubah
| File | Perubahan |
|---|---|
| app/build.gradle | Tanda tangan debug tetap dari signing/debug.keystore.b64; versionCode otomatis (menit sejak 1970) |
| .github/workflows/android.yml | Cek versionCode menyesuaikan; verifikasi sertifikat APK |
| app/src/main/cpp/main.cpp | Cache tekstur per file DDS; bidang shadow disembunyikan; truk acak; budget tekstur 12->32 MB dan 24->48 MB; log nama part dan rotasi roda |
| app/src/main/cpp/renderer.cpp | Truk tampak depan (goyang halus); skala berdasarkan tinggi; roda ikut dihitung; lantai dan posisi menu seperti PC; teks tebal + pantulan; warna menu aktif tetap oranye; area sentuh menu; geser kotak FPS |
| app/src/main/cpp/gl_texture.cpp | GL_REPEAT untuk tekstur pangkat dua |
| app/src/main/cpp/font_renderer.cpp, .h | Fungsi setTextMirror untuk pantulan teks |
| CHANGES.md | Baru (file ini) |

## Belum dikerjakan / perlu dicek
- 4 truk transparan di belakang dan kotak-kotak grid seperti di PC.
- Font asli PC (masih Poppins, ditebalkan).
- Log lama: hanya 2 dari 22 part Renault yang tampil. Cek apakah lampu/grill/bumper ikut tersembunyi (lihat baris "PMG part" di log).
- Roda: posisi locator depan dan belakang di log sama tinggi; perlu screenshot build baru.
- Format DDS shadow.dds belum didukung.

## Tambahan v4
- (v4, SALAH, sudah diganti v5) roda diputar 180 derajat.
- renderer.cpp: pantulan pakai depth pre-pass (tidak tembus bertumpuk); bayangan kolong truk; goyang truk diperlebar.
- Belum: kaca masih hitam (belum transparan), warna cat masih abu-abu.

## Tambahan v5
- main.cpp: rotasi locator roda (+-90 derajat) dibuang; roda hanya memakai posisi dan skala locator.
- Dari log: part lampu yang disembunyikan (head_l, brake_l, blinker, reverse_l) kemungkinan efek lampu menyala, dibiarkan.

## Tambahan v6
| File (app/src/main/cpp/) | Perubahan |
|---|---|
| dds_texture.cpp, .h, dds_decode.cpp | DDS tanpa kompresi dengan mask apa saja (8/16/24/32 bit, luminance, alpha) |
| renderer.cpp, renderer.h | Kaca tembus pandang, warna cat per tekstur, bayangan dari shadow.dds (siluet lama jadi cadangan) |
| main.cpp | Part "shadow" ditampilkan; tentukan gaya kaca/cat/bayangan; log DDS yang gagal |

Catatan: warna cat dipilih manual per merk (bukan dibaca dari file game).

## Tambahan v7
| File (app/src/main/cpp/) | Perubahan |
|---|---|
| truck_interior.h, truck_interior.cpp (BARU) | loadTruckInterior(): memuat <folder truk>/interior/*.pmg, tanpa OpenGL, bisa dipakai lagi untuk in-game |
| CMakeLists.txt | Daftarkan truck_interior.cpp |
| main.cpp | Interior dipasang di truk lobby; batas mesh detached dinaikkan; batas material 128 |

In-game (dunia, kamera kabin, setir) belum ada. Yang disiapkan baru pemuat model interiornya.
