# NEXUS Smart Relay — ESP32 + Vercel

Proyek kendali 4 channel relay dari dashboard web dan 4 tombol fisik. Backend berjalan sebagai Vercel Functions dan status disimpan di Upstash Redis melalui REST API.

## Kemampuan

- Kontrol ON/OFF setiap relay dari dashboard.
- Satu tombol fisik per channel; setiap tekan akan toggle ON/OFF.
- Perubahan tombol fisik disinkronkan ke dashboard.
- Tambah, hapus, dan ubah nama channel dari website.
- Dashboard maksimal 4 channel karena firmware menyediakan 4 output fisik.
- Status aktual, status target, status koneksi ESP32, dan daftar aktivitas.
- Dashboard dilindungi `DASHBOARD_KEY`; perangkat dilindungi `DEVICE_TOKEN`.

## Pemetaan pin yang digunakan

Pin di bawah untuk ESP32 DevKit berbasis ESP32-WROOM:

| Channel | IN relay | Tombol |
|---|---:|---:|
| Relay 1 | GPIO 21 | GPIO 13 |
| Relay 2 | GPIO 22 | GPIO 26 |
| Relay 3 | GPIO 23 | GPIO 14 |
| Relay 4 | GPIO 25 | GPIO 27 |

Logika relay adalah **ACTIVE HIGH**: GPIO HIGH = relay ON, GPIO LOW = relay OFF.

### Mengapa pin awal disesuaikan?

Daftar awal memakai D15 dua kali untuk relay 1 dan relay 4, sehingga kedua relay tidak dapat dikendalikan secara terpisah. GPIO 2, 12, dan 15 juga merupakan pin strapping pada ESP32 klasik dan dapat memengaruhi proses boot dalam kondisi tertentu. Karena itu firmware memakai GPIO 21/22/23/25 untuk relay dan GPIO 13/26/14/27 untuk tombol.

## Rangkaian tegangan rendah

1. `GPIO 21` ESP32 → `IN1` modul relay.
2. `GPIO 22` ESP32 → `IN2` modul relay.
3. `GPIO 23` ESP32 → `IN3` modul relay.
4. `GPIO 25` ESP32 → `IN4` modul relay.
5. `5V` dari catu daya eksternal yang sesuai → `VCC` modul relay.
6. `GND` catu daya eksternal → `GND` modul relay dan `GND` ESP32 (ground bersama untuk modul non-isolated biasa).
7. Tombol 1 dipasang di antara `GPIO 13` dan `GND`.
8. Tombol 2 dipasang di antara `GPIO 26` dan `GND`.
9. Tombol 3 dipasang di antara `GPIO 14` dan `GND`.
10. Tombol 4 dipasang di antara `GPIO 27` dan `GND`.

Firmware mengaktifkan `INPUT_PULLUP`, jadi tombol tidak memerlukan resistor eksternal: saat ditekan, input terbaca LOW. Relay membutuhkan catu daya sesuai spesifikasi modul; gunakan catu 5V stabil yang cukup untuk modul 4 channel. **Pastikan input modul relay menerima logika HIGH 3,3V dari ESP32. Jangan pernah menghubungkan pin GPIO ESP32 ke 5V.** ESP32 dapat tetap diberi daya melalui USB.

Untuk pengujian awal gunakan beban DC tegangan rendah yang sesuai. Jangan merakit atau menyambungkan sisi listrik PLN/220V sendiri; bagian tersebut berisiko sengatan listrik dan kebakaran dan harus ditangani orang dewasa/teknisi yang kompeten dengan enclosure dan proteksi yang sesuai.

## 1. Siapkan database Upstash Redis

1. Buat database Redis di Upstash.
2. Buka halaman database lalu salin nilai **HTTPS REST URL** dan **REST Token**.
3. Simpan kedua nilai tersebut sebagai environment variable Vercel, bukan di file frontend.

## 2. Deploy ke Vercel

1. Upload folder proyek ini ke repository GitHub.
2. Import repository tersebut dari dashboard Vercel.
3. Pilih preset **Other** bila Vercel meminta framework. Tidak ada build command yang diperlukan; `index.html` adalah halaman utama dan file di `api/` menjadi fungsi API.
4. Di Project Settings → Environment Variables, buat empat variabel berikut:

| Variable | Isi |
|---|---|
| `UPSTASH_REDIS_REST_URL` | REST URL dari database Upstash |
| `UPSTASH_REDIS_REST_TOKEN` | REST Token dari database Upstash |
| `DASHBOARD_KEY` | Kunci rahasia untuk membuka dashboard |
| `DEVICE_TOKEN` | Token rahasia untuk autentikasi ESP32 |

Gunakan dua token acak yang panjang dan berbeda untuk `DASHBOARD_KEY` serta `DEVICE_TOKEN`. Jangan menaruh token Upstash di HTML atau firmware. Setelah menambahkan environment variable, lakukan redeploy.

## 3. Siapkan firmware ESP32

1. Buka `firmware/SmartRelayESP32.ino` di Arduino IDE.
2. Pasang board package ESP32 yang sesuai dengan board kamu.
3. Dari Library Manager Arduino IDE, instal **ArduinoJson** versi 6 oleh Benoit Blanchon.
4. Isi `WIFI_SSID` dan `WIFI_PASSWORD`.
5. Isi `API_BASE` dengan URL Vercel, contoh `https://nama-project.vercel.app` tanpa garis miring di akhir.
6. Isi `DEVICE_TOKEN` dengan nilai yang sama persis seperti environment variable `DEVICE_TOKEN` di Vercel.
7. Pilih board ESP32 Dev Module (sesuaikan dengan board yang digunakan), pilih port yang benar, lalu upload.
8. Buka Serial Monitor pada 115200 baud untuk melihat status WiFi dan sinkronisasi.

## 4. Gunakan dashboard

1. Buka domain Vercel kamu.
2. Masukkan nilai `DASHBOARD_KEY` ketika diminta.
3. Tombol **Tambah channel** menambahkan channel pada slot GPIO hardware yang masih kosong.
4. Tombol toggle mengubah target ON/OFF. Status aktual akan berubah setelah ESP32 menerima perintah.
5. Tombol fisik akan mengubah relay lokal dan mengirim perubahan ke cloud agar dashboard ikut diperbarui.
6. Menghapus channel menghapusnya dari daftar dashboard; ketika ESP32 menerima konfigurasi terbaru, output fisik yang bersangkutan dimatikan.

## Cara kerja sinkronisasi

- ESP32 mengambil konfigurasi/perintah cloud setiap 3 detik melalui `GET /api/device`.
- ESP32 mengirim heartbeat dan status aktual sekitar setiap 15 detik melalui `POST /api/device`.
- Perubahan dari tombol fisik dikirim segera melalui `POST /api/device`.
- Dashboard membaca status sekitar setiap 3,5 detik.
- Dashboard menandai ESP32 online bila heartbeat terakhir diterima dalam 45 detik.

Interval dapat disesuaikan di bagian konfigurasi firmware. Interval lebih pendek membuat respons lebih cepat tetapi menambah jumlah request database.

## Catatan keamanan dan batasan

- Hanya 4 channel fisik yang tersedia. Menambah channel melalui website tidak dapat membuat pin relay fisik baru.
- `DASHBOARD_KEY` dan `DEVICE_TOKEN` adalah kunci akses. Jangan membagikannya atau mengunggahnya ke repository publik.
- Firmware contoh memakai `WiFiClientSecure::setInsecure()` agar mudah diuji pada deployment pertama. Mode ini tidak memvalidasi sertifikat TLS server; untuk penggunaan produksi, pasang CA root certificate yang sesuai pada firmware.
- Penghapusan channel dari dashboard tidak melepaskan sambungan kabel. Firmware akan mematikan output terkait setelah menerima konfigurasi baru.


## 5. Tes fungsi API setelah deployment

Setelah push ke GitHub dan deployment Vercel berstatus Ready, buka:

- `https://DOMAIN-VERCEL-KAMU.vercel.app/api/ping` — harus mengembalikan HTTP 200 dan `{"ok":true,"message":"Vercel API aktif"}`.
- `https://DOMAIN-VERCEL-KAMU.vercel.app/api/device` — tanpa header token harus mengembalikan HTTP 401. Ini menandakan route tersedia dan pemeriksaan token aktif.

Jika `/api/ping` masih 404, periksa Vercel Project Settings → General → Root Directory harus menunjuk ke folder yang langsung berisi `index.html`, `api/`, `lib/`, `package.json`, dan `vercel.json`. Pada Settings → Build and Deployment, gunakan Framework Preset `Other`, kosongkan Build Command dan Output Directory jika sebelumnya diisi. Pastikan deployment berasal dari commit terbaru.

Jika membuat project Vercel baru, tambahkan lagi keempat Environment Variables (`UPSTASH_REDIS_REST_URL`, `UPSTASH_REDIS_REST_TOKEN`, `DASHBOARD_KEY`, `DEVICE_TOKEN`) di project baru, lalu redeploy. Environment Variables tidak otomatis berpindah dari project Vercel lama.
