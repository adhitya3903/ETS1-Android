# ETS1-Android v8 (gabungan semua perbaikan sebelumnya)

Belum di-build atau dites di HP. main.cpp dicek oleh GitHub Actions saat build.

| File (app/src/main/cpp/) | Perubahan v8 |
|---|---|
| renderer.cpp | Alpha tekstur tidak lagi dianggap transparan (pantulan ban, tekstur bolong); bayangan kolong lembut; loading bar berjalan dari 0 |
| main.cpp | Warna cat hanya untuk material cat; interior/model.pmg pakai filter posisi yang lebih longgar; log isi MAT dan ukuran interior |

Daftar perubahan v1-v7 ada di CHANGES.md.

Cek setelah build: plat/lampu/grill tiap truk, pantulan ban, bayangan, loading bar, setir.
Kalau masih salah, kirim screenshot dan log (baris `MAT[` dan `Interior`).
