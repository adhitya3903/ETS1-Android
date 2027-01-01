# Daftar perubahan (gabungan v1 + v2 + v3)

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
