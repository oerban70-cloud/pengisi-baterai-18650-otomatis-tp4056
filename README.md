# Pengisi Baterai 18650 Otomatis — ESP32 + Modul TP4056 + Relay + LCD I2C

Baterai 18650 yang dicas semalaman tanpa pengawasan terus menerima arus
melewati 4,2 volt sampai panas dan cepat rusak. Alat ini mengawasi
tegangan baterai sendiri: ESP32 membaca tegangan lewat pembagi tegangan
(ADC), menampilkannya di LCD, dan memutus arus pengisian lewat relay
begitu baterai penuh — lalu menyambung lagi saat tegangan turun. Modul
TP4056 sendiri sudah membatasi tegangan akhir di 4,2 volt; relay di sini
adalah pengaman lapis kedua yang dikendalikan ESP32.

> 🎥 **Video demo (YouTube Shorts):** https://www.youtube.com/shorts/DoJ_Xvgyzk8

## Angka yang dipakai alat ini

- Baterai 18650 Li-ion: tegangan nominal **3,7 V**, penuh **4,2 V**,
  kosong sekitar **3,0 V**; mengisi melewati 4,2 V merusak sel dan
  berisiko panas.
- Modul TP4056: pengisi Li-ion satu sel, arus pengisian **1 A**
  (resistor program 1,2 kΩ), tegangan akhir pengisian **4,2 V**, catu
  masuk 4,5–5,5 V (USB 5 V); varian berproteksi DW01 memutus beban
  sendiri di sekitar 2,4 V.
- Pembagi tegangan **100 kΩ + 100 kΩ**: tegangan ke ADC = setengah
  tegangan baterai (4,2 V -> 2,1 V, aman di bawah 3,3 V), faktor
  pengali 2,0.
- ADC ESP32 12-bit (0–4095); `analogReadMilliVolts` memberi hasil dalam
  milivolt yang sudah dikalibrasi.
- Relay 1 channel aktif LOW: IN LOW = kontak menutup (mengisi),
  IN HIGH = kontak membuka (berhenti mengisi).
- LCD 16x2 I2C alamat 0x27 (sebagian modul 0x3F), SDA GPIO21, SCL GPIO22.

## Cara kerja

ESP32 membaca ADC tiap 1 detik (rata-rata 16 sampel), mengubahnya jadi
tegangan baterai lewat faktor pembagi tegangan, lalu LCD menampilkan
tegangan + status (MENGISI / PENUH / KOSONG).

**Penuh:** tegangan mencapai 4,20 V -> relay MATI (kontak NO membuka,
arus dari adaptor 5 V ke TP4056 putus), LED hijau menyala, buzzer
berbunyi dua kali, LCD menulis PENUH.

**Isi lagi:** tegangan turun ke 4,00 V -> relay MENYALA lagi
(histeresis supaya relay tidak bergetar on-off di sekitar tegangan penuh).

**Kosong:** tegangan di bawah 3,00 V -> status KOSONG: buzzer berbunyi
panjang tiap 10 detik, LCD menulis KOSONG — baterai jangan dipakai lagi
sampai diisi. Relay tetap menyala supaya baterai bisa pulih.

**Opsional Telegram:** `USE_TELEGRAM 1` di bagian atas sketch mengirim
pesan Telegram saat baterai penuh dan saat kosong (isi SSID, token bot,
dan chat ID dulu; tanpa itu sketch tetap jalan penuh tanpa WiFi).

## Wiring

| Komponen | Pin modul | ESP32 / lain |
|---|---|---|
| Pembagi tegangan | BAT+ -> R1 100 kΩ | GPIO34 (ADC) |
| Pembagi tegangan | GPIO34 -> R2 100 kΩ | GND |
| Baterai 18650 | + | BAT+ TP4056 |
| Baterai 18650 | - | BAT- TP4056 |
| Modul TP4056 | IN+ | NO relay |
| Modul TP4056 | IN- | GND |
| Modul TP4056 | OUT+ / OUT- | Beban (opsional) |
| Relay 1ch aktif LOW | VCC | 5V |
| Relay 1ch aktif LOW | GND | GND |
| Relay 1ch aktif LOW | IN | GPIO26 |
| Relay 1ch aktif LOW | COM | Adaptor USB 5V |
| Relay 1ch aktif LOW | NO | IN+ TP4056 |
| LCD 16x2 I2C (0x27) | SDA | GPIO21 |
| LCD 16x2 I2C (0x27) | SCL | GPIO22 |
| LCD 16x2 I2C (0x27) | VCC | 5V |
| LCD 16x2 I2C (0x27) | GND | GND |
| LED hijau (penuh) | Anoda via resistor 220 Ω | GPIO25 |
| LED hijau (penuh) | Katoda | GND |
| Buzzer aktif HIGH | + | GPIO27 |
| Buzzer aktif HIGH | - | GND |
| ESP32 | VIN | USB 5V |
| ESP32 | GND | GND |

Skema lengkap: [schematic.png](schematic.png)

> PERINGATAN: jangan hubungkan adaptor 5V langsung ke pin 5V ESP32
> bersamaan dengan USB — pakai satu sumber catu untuk ESP32.

## Konfigurasi

Semua pengaturan ada di bagian atas sketch, tanpa magic number:

- `USE_TELEGRAM` — 0 mati (default), 1 kirim notifikasi Telegram.
- `TEGANGAN_PENUH_V` — 4,20 (relay mati).
- `TEGANGAN_ISI_LAGI_V` — 4,00 (relay nyala lagi).
- `TEGANGAN_KOSONG_V` — 3,00 (peringatan kosong).
- `RESISTOR_R1_OHM` / `RESISTOR_R2_OHM` — 100000 / 100000.
- `INTERVAL_BACA_MS` — 1000 (baca tiap 1 detik).
- `JUMLAH_SAMPEL_ADC` — 16 (rata-rata tiap pembacaan).
- `ALAMAT_LCD` — 0x27 (sebagian modul memakai 0x3F).

## Compile terverifikasi

Diuji dengan arduino-cli 1.6.0, ESP32 core 4.0.0, board esp32:esp32:esp32:

| Varian | Flash | RAM |
|---|---|---|
| Default (`USE_TELEGRAM 0`) | 325.273 byte (24% dari 1.310.720) | 24.712 byte (7% dari 327.680) |
| Telegram (`USE_TELEGRAM 1`) | 1.097.453 byte (83% dari 1.310.720) | 52.000 byte (15% dari 327.680) |

Sketch 11.479 byte.

## Library yang dipakai

Semua ada di folder [libraries/](libraries/) (folder library di top-level
zip, tinggal ekstrak ke folder libraries Arduino):

- LiquidCrystal_I2C 1.1.2
- UniversalTelegramBot 1.3.0 (hanya bila `USE_TELEGRAM 1`)
- ArduinoJson 6.21.5 (hanya bila `USE_TELEGRAM 1`)

## Lisensi

MIT — lihat [LICENSE](LICENSE).
