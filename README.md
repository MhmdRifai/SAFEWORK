# 🛡️ SAFEWORK — Smart IoT Wearable & Real-Time K3 Safety Monitoring System

![Platform](https://img.shields.io/badge/Hardware-ESP32%20DevKitC-blue?style=for-the-badge&logo=espressif)
![RTOS](https://img.shields.io/badge/Firmware-FreeRTOS%20Dual--Core-00979D?style=for-the-badge)
![Edge AI](https://img.shields.io/badge/Edge%20AI-Random%20Forest%20(%3C30%C2%B5s)-orange?style=for-the-badge)
![Backend](https://img.shields.io/badge/Backend-FastAPI%20%2B%20WebSocket-009688?style=for-the-badge&logo=fastapi)
![Protocol](https://img.shields.io/badge/IoT%20Protocol-MQTT%20(HiveMQ)-660066?style=for-the-badge&logo=mqtt)

---

## 📖 Tentang Proyek

**SAFEWORK** adalah sistem pemantauan Keselamatan dan Kesehatan Kerja (K3) industri berbasis *Internet of Things* (IoT) dan *Edge Machine Learning*. Proyek ini dirancang untuk menjawab tantangan tingginya risiko kecelakaan kerja di area operasional seperti pabrik manufaktur, gudang logistik, dan area konstruksi—di mana kondisi pekerja seperti jatuh mendadak, kelelahan fisik ekstrem (*fatigue*), maupun permintaan bantuan darurat sering terlambat diketahui oleh pengawas lapangan.

Sistem ini terdiri dari dua bagian utama yang saling terintegrasi secara *real-time*:
1. **Perangkat Wearable Pintar (ESP32 Edge Node):** Dipakai oleh pekerja untuk membaca parameter fisiologis (detak jantung) dan kinematik (akselerasi serta orientasi gerak 3-sumbu), melokalisasi zona kerja berbasis *Bluetooth Low Energy* (BLE), serta menjalankan inferensi *Machine Learning* langsung di dalam mikrokontroler tanpa bergantung pada koneksi internet untuk keputusan darurat lokal.
2. **Control Room Dashboard (Web Application):** Pusat kendali berbasis FastAPI dan WebSocket yang menerima telemetri dari seluruh armada pekerja melalui protokol MQTT, menyimpan log insiden ke database, menampilkan grafik vital secara langsung, serta memungkinkan supervisor mengirim perintah alarm dua arah ke perangkat pekerja.

### 🔗 Tautan Demo Interaktif
* **Simulasi Perangkat Keras (Wokwi Web):** [Buka Simulator SAFEWORK](https://wokwi.com/projects/481854237223002113)
* **Dashboard Control Room:** `https://safework-k3-dashboard.onrender.com` *(sesuaikan dengan URL Render kamu)*
* **MQTT Broker & Namespace:** `broker.hivemq.com:1883` (`safework-k3-simulasi`)

---

## 🎯 Kegunaan & Manfaat Sistem

Penerapan SAFEWORK memberikan manfaat langsung di lingkungan kerja industri:

* **Bagi Pekerja Lapangan:**
  * Mendapatkan perlindungan otomatis saat mengalami kecelakaan jatuh (*fall incident*) meskipun pekerja dalam kondisi tidak sadarkan diri dan tidak sempat menekan tombol bantuan.
  * Mendapatkan peringatan dini langsung di pergelangan/lengan melalui getaran, bunyi alarm, dan indikator warna layar ketika tingkat kelelahan fisiologis memasuki zona berbahaya.
  * Memiliki akses cepat ke tombol fisik **SOS** untuk memanggil tim medis/K3 dalam hitungan detik.
* **Bagi Supervisor & Tim Tanggap Darurat (K3):**
  * Memantau kondisi kesehatan, tingkat kelelahan, dan posisi zona seluruh pekerja (`SAFE-A`, `SAFE-B`, `SAFE-C`) secara serentak dari satu layar pusat tanpa harus berkeliling ke setiap titik secara manual.
  * Mengetahui lokasi zona terakhir pekerja secara akurat saat alarm darurat berbunyi sehingga proses evakuasi jauh lebih cepat.
  * Mengendalikan status insiden dari jarak jauh (membungkam buzzer saat petugas sudah tiba di lokasi atau mereset status setelah penanganan selesai).
* **Bagi Manajemen & Perusahaan:**
  * Meminimalkan risiko *zero-accident failure* dan waktu henti operasional (*downtime*) akibat kecelakaan kerja.
  * Memiliki rekam jejak digital (*audit log*) otomatis atas setiap insiden, waktu respons penanganan, dan tren beban kerja harian untuk evaluasi standar keselamatan K3.

---

## ⚙️ Fitur Utama Sistem

### 1. Fitur Perangkat Wearable (Edge Hardware & Firmware)
* **Pemrosesan Paralel Dual-Core FreeRTOS:** Memisahkan tugas pembacaan sensor dan keselamatan kritis (`Core 1`, 50 Hz) dari tugas komputasi AI, jaringan MQTT, dan tampilan layar (`Core 0`) agar respons keselamatan tidak pernah terhambat latensi jaringan.
* **Deteksi Jatuh Multi-Tahap (*4-Stage Fall State Machine*):** Memvalidasi urutan fase **`FREEFALL`** ($<0.55g$) $\rightarrow$ **`IMPACT`** ($>2.4g$) $\rightarrow$ **`POST_FALL_IMMOBILITY`** (diam pasca-benturan) $\rightarrow$ **`FALL_CONFIRMED`** untuk mencegah *false alarm* akibat aktivitas normal seperti berlari atau melompat.
* **Deteksi Kelelahan Berbasis Edge AI (`EDGE_RF`):** Menjalankan model *Random Forest* tertanam di ESP32 dengan waktu eksekusi **~29–30 µs** menggunakan 4 fitur jendela 10 detik (*HR Mean*, *HR Delta*, *Accel RMS*, dan *Movement Intensity*).
* **Lokalisasi Zona BLE Anti-Fluktuasi:** Mengidentifikasi keberadaan pekerja di zona **Production (`SAFE-A`)**, **Warehouse (`SAFE-B`)**, dan **Assembly (`SAFE-C`)** menggunakan *Exponential Moving Average* (EMA) dan *Hysteresis* agar status lokasi stabil di area perbatasan.
* **Kontrol Darurat Fisik & Lokal:** Dilengkapi tombol **SOS** untuk pemicu darurat manual dan tombol **Cancel** (klik singkat untuk *Silence* buzzer, tahan 2 detik untuk *Clear* insiden) beserta indikator layar TFT berwarna.

### 2. Fitur Control Room Dashboard (Backend & Web UI)
* **Pemantauan Multi-Pekerja (*Dynamic Fleet Discovery*):** Mendeteksi dan menampilkan kartu status untuk banyak perangkat sekaligus (`SAFEWORK-01`, `SAFEWORK-02`, `SAFEWORK-03`, dst.) secara otomatis.
* **Streaming Data Real-Time (WebSocket):** Memperbarui angka detak jantung, magnitudo akselerasi, skor kelelahan, dan grafik garis interaktif setiap 2 detik tanpa perlu me-refresh halaman browser.
* **Deteksi Perangkat Terputus (*MQTT Last Will & Testament*):** Otomatis menandai perangkat menjadi `OFFLINE` apabila alat kehilangan daya atau terputus dari jaringan secara mendadak.
* **Kendali Dua Arah (*Two-Way Remote Control*):** Menyediakan tombol **Silence Alarm**, **Clear Incident**, dan **Silence All** di halaman web yang langsung dieksekusi oleh mikrokontroler pekerja melalui topik perintah MQTT.
* **Penyimpanan Riwayat Otomatis:** Mencatat seluruh telemetri dan log kejadian darurat ke database SQLite untuk kebutuhan analisis pasca-kejadian.

---

## 📸 Dokumentasi Visual Sistem

### 1. Tampilan Dashboard Control Room
![Tampilan Dashboard SAFEWORK](assets/dashboard-preview.png)
*Antarmuka pusat pemantauan multi-pekerja yang menampilkan status keselamatan (`SAFE`, `WARNING`, `DANGER`), grafik detak jantung real-time, lokasi zona BLE, serta panel kendali alarm darurat.*

### 2. Gambar Wiring Rangkaian Elektronik
![Gambar Wiring SAFEWORK](assets/wiring-diagram.png)
*Skematik pengkabelan komponen pada ESP32 DevKitC meliputi layar TFT ILI9341 (SPI), sensor gerak MPU6050 (I2C), tombol SOS dan Cancel, indikator LED/buzzer, serta potensiometer simulasi detak jantung dan zona BLE.*

### 3. Tampilan Desain 3D Perangkat Wearable
![Desain 3D Alat SAFEWORK](assets/3d-design.png)
*Desain casing (enclosure) 3D ergonomis perangkat SAFEWORK yang dirancang ringkas untuk penggunaan di area kerja industri.*

### 4. Tampilan Layar LCD / TFT pada Alat
![Tampilan LCD SAFEWORK](assets/lcd-display.png)
*Tampilan antarmuka langsung pada layar TFT ILI9341 2.8" yang menginformasikan status keselamatan, detak jantung (BPM), zona ruangan, tingkat kelelahan, dan status koneksi MQTT kepada pekerja.*

---

## 🏗️ Arsitektur & Alur Data

```mermaid
flowchart LR
    subgraph EDGE["1. Wearable Node (ESP32 FreeRTOS)"]
        S1["MPU6050 IMU & HR Sensor"] --> C1["Core 1: Fall Detection & Emergency"]
        S2["BLE Scanner & 10s Window"] --> C0["Core 0: Edge Random Forest (<30 µs)"]
        C1 --> TFT["Layar TFT ILI9341 + Buzzer/LED"]
        C0 --> TFT
    end

    subgraph BROKER["2. MQTT Broker"]
        MQTT["HiveMQ (safework-k3-simulasi)"]
    end

    subgraph CLOUD["3. Backend & Dashboard"]
        API["FastAPI + MQTT Worker"] --> DB[("SQLite Database")]
        API <--> WS["WebSocket Stream"]
        WS <--> UI["Web Control Room Dashboard"]
    end

    C0 -- "Telemetry & Alert" --> MQTT
    MQTT -- "Command (SILENCE / CLEAR)" --> C0
    MQTT <--> API
```

---

## 🔌 Pemetaan Pin Hardware (Pinout ESP32)

| Komponen | Pin Modul | Pin ESP32 | Antarmuka / Fungsi |
| :--- | :--- | :--- | :--- |
| **IMU Sensor (MPU6050)** | `SDA` / `SCL` | `GPIO 21` / `GPIO 22` | I2C — Pembacaan akselerasi & giroskop |
| **Layar TFT (ILI9341)** | `CS` / `RST` / `D/C` | `GPIO 5` / `GPIO 4` / `GPIO 16` | SPI — Kontrol layar status wearable |
| **Layar TFT (ILI9341)** | `MOSI` / `SCK` / `MISO` | `GPIO 23` / `GPIO 18` / `GPIO 19` | SPI — Jalur data grafis layar |
| **Sensor Detak Jantung** | `SIG` (Potentiometer HR) | `GPIO 34` (ADC1) | Input simulasi detak jantung (BPM) |
| **Sensor Zona BLE** | `SIG` (Potentiometer Zone) | `GPIO 35` (ADC1) | Input simulasi RSSI & perpindahan zona |
| **Tombol Darurat (SOS)** | `PIN 1` | `GPIO 27` (`INPUT_PULLUP`) | Pemicu manual kondisi darurat (`DANGER`) |
| **Tombol Cancel / Ack** | `PIN 1` | `GPIO 14` (`INPUT_PULLUP`) | Klik singkat: *Silence* \| Tahan 2 detik: *Clear* |
| **Indikator Getar (LED)** | `Anoda (+220Ω)` | `GPIO 25` | Aktuator peringatan visual & getar |
| **Piezo Buzzer** | `Positif (+)` | `GPIO 26` | Alarm audio darurat |

---

## 📂 Struktur Direktori

```text
SAFEWORK/
├── assets/                     # Dokumentasi gambar (dashboard, wiring, 3D design, LCD)
├── backend/                    # Server Cloud & Control Room Dashboard
│   ├── main.py                 # FastAPI server, MQTT client & WebSocket broadcaster
│   ├── simulate_workers.py     # Simulator armada multi-pekerja (SAFEWORK-02 & 03)
│   ├── train_fatigue_model.py  # Skrip pelatihan & evaluasi model Random Forest
│   ├── requirements.txt        # Daftar pustaka Python
│   └── static/
│       └── index.html          # Antarmuka web Control Room Dashboard
├── include/                    # File header konfigurasi firmware (pins.h, config.h)
├── src/                        # Kode sumber modular C++ (ble, comms, display, fatigue, safety, sensors, tasks)
├── diagram.json                # Skematik rangkaian Wokwi
├── platformio.ini              # Konfigurasi build PlatformIO
└── README.md                   # Dokumentasi proyek
```

---

## 🚀 Cara Menjalankan Proyek

### 1. Simulasi Perangkat Keras via Wokwi Web
1. Buka tautan proyek Wokwi: **[wokwi.com/projects/481854237223002113](https://wokwi.com/projects/481854237223002113)**.
2. Tekan tombol **Play (▶)** hijau untuk memulai simulasi ESP32.
3. Tunggu beberapa detik hingga layar TFT menampilkan **`MQTT: ON`** dan **`STATUS: SAFE`**.

### 2. Menjalankan Backend & Dashboard di Komputer Lokal
1. Masuk ke folder `backend` dan instal dependensi:
   ```bash
   cd backend
   pip install -r requirements.txt
   ```
2. Jalankan server dashboard:
   ```bash
   python main.py
   ```
3. Buka browser dan akses **`http://127.0.0.1:8000`**.
4. *(Opsional)* Jalankan `python simulate_workers.py` di terminal terpisah untuk menyimulasikan pekerja tambahan (`SAFEWORK-02` dan `SAFEWORK-03`).

### 3. Deploy Dashboard 24/7 ke Cloud (Render)
1. Push repositori ini ke GitHub.
2. Buat layanan baru di **[render.com](https://render.com)** (**New + → Web Service**) dan hubungkan ke repositori `SAFEWORK`.
3. Atur **Root Directory** ke `backend`, **Build Command** ke `pip install -r requirements.txt`, dan **Start Command** ke `python main.py`.
4. Setelah aktif, dashboard dapat diakses 24 jam melalui URL `https://....onrender.com` dan langsung tersinkronisasi dengan simulasi Wokwi Web.

---

## 🧪 Panduan Pengujian Fitur

| Aksi / Input | Fitur yang Diuji | Hasil yang Diharapkan |
| :--- | :--- | :--- |
| **Putar Potensiometer Atas** | Monitoring Detak Jantung | Nilai BPM pada layar TFT dan grafik dashboard berubah secara *real-time*. |
| **Putar Potensiometer Bawah** | Lokalisasi Zona BLE | Zona berpindah mulus antar `SAFE-A`, `SAFE-B`, dan `SAFE-C`. |
| **Tekan Tombol Merah (`SOS`)** | Tombol Darurat Manual | Buzzer berbunyi, LED menyala, layar TFT dan dashboard berubah menjadi `DANGER`. |
| **Ketik `4` + Enter di Serial Monitor** | Deteksi Jatuh Otomatis | Sistem melewati fase `FREEFALL` $\rightarrow$ `IMPACT` $\rightarrow$ `IMMOBILITY` $\rightarrow$ `FALL_CONFIRMED`. |
| **Ketik `6` + Enter di Serial Monitor** | Deteksi Kelelahan AI | Model `EDGE_RF` mendeteksi kelelahan tinggi (`HIGH`) dan mengubah status menjadi `WARNING`. |
| **Klik `Silence Alarm` di Web** | Kendali Jarak Jauh Tahap 1 | Buzzer perangkat berhenti berbunyi, status bahaya tetap tercatat di dashboard. |
| **Klik `Clear Incident` di Web** | Kendali Jarak Jauh Tahap 2 | Insiden ditutup dan seluruh status kembali ke kondisi normal (`SAFE`). |