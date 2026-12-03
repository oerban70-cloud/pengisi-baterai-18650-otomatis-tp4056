// PengisiBaterai18650 — Pengisi baterai 18650 otomatis
// ESP32 + modul TP4056 + relay 1 channel + LCD I2C 16x2
// ---------------------------------------------------------------------------
// Baterai 18650 yang dicas semalaman tanpa pengawasan terus menerima arus
// melewati 4,2 volt sampai panas dan cepat rusak. Alat ini mengawasi
// tegangan baterai sendiri: ESP32 membaca tegangan lewat pembagi tegangan
// (ADC), menampilkannya di LCD, dan memutus arus pengisian lewat relay
// begitu baterai penuh — lalu menyambung lagi saat tegangan turun.
// Modul TP4056 sendiri sudah membatasi tegangan akhir di 4,2 volt;
// relay di sini adalah pengaman lapis kedua yang dikendalikan ESP32.
//
// Cara kerja:
//   - Tiap 1 detik ESP32 membaca ADC (rata-rata 16 sampel), mengubahnya
//     jadi tegangan baterai lewat faktor pembagi tegangan, lalu LCD
//     menampilkan tegangan + status (MENGISI / PENUH / KOSONG).
//   - Tegangan mencapai 4,20 V -> relay MATI (kontak NO membuka, arus
//     dari adaptor 5 V ke TP4056 putus), LED hijau menyala, buzzer
//     berbunyi dua kali, LCD menulis PENUH.
//   - Tegangan turun ke 4,00 V -> relay MENYALA lagi (histeresis supaya
//     relay tidak bergetar on-off di sekitar tegangan penuh).
//   - Tegangan di bawah 3,00 V -> status KOSONG: buzzer berbunyi panjang
//     tiap 10 detik, LCD menulis KOSONG — baterai jangan dipakai lagi
//     sampai diisi. (Varian modul TP4056 berproteksi DW01 juga memutus
//     beban sendiri di sekitar 2,4 V.)
//   - Opsional: USE_TELEGRAM 1 mengirim pesan Telegram saat baterai
//     penuh dan saat kosong (isi SSID, token bot, dan chat ID dulu).
//
// Wiring (lihat schematic.png):
//   Pembagi tegangan: BAT+ -> R1 100 kOhm -> GPIO34 -> R2 100 kOhm -> GND
//     (tegangan ke ADC = setengah tegangan baterai; 4,2 V -> 2,1 V)
//   Baterai 18650: + ke BAT+ TP4056, - ke BAT- TP4056 (holder baterai)
//   Modul TP4056: IN+ <- NO relay, IN- <- GND; OUT+ / OUT- = beban
//     (opsional); LED merah = sedang mengisi, LED hijau modul = penuh.
//   Relay 1ch aktif LOW: VCC -> 5V, GND -> GND, IN -> GPIO26,
//     COM <- adaptor USB 5V, NO -> IN+ TP4056, NC tidak dipakai.
//   LCD 16x2 I2C (0x27): SDA -> GPIO21, SCL -> GPIO22, VCC -> 5V,
//     GND -> GND.
//   LED hijau (penuh): anoda -> GPIO25 lewat resistor 220 Ohm, katoda -> GND.
//   Buzzer aktif HIGH: + -> GPIO27, - -> GND.
//   ESP32 dicatu USB 5V; adaptor 5V kedua mencatu relay + TP4056.
//   PERINGATAN: jangan hubungkan adaptor 5V langsung ke pin 5V ESP32
//   bersamaan dengan USB — pakai satu sumber catu untuk ESP32.
//
// Library yang dipakai:
//   LiquidCrystal_I2C 1.1.2 — lihat folder libraries/
//   (opsional, bila USE_TELEGRAM 1) UniversalTelegramBot 1.3.0 +
//   ArduinoJson 6.21.5
// ---------------------------------------------------------------------------

// ------------------------- Saklar fitur ------------------------------------
// 1 = kirim notifikasi Telegram saat baterai penuh / kosong (isi data
// WiFi + bot di bawah dulu); 0 = mati (tanpa WiFi, tanpa internet).
#define USE_TELEGRAM 0

#include <Wire.h>
#include <LiquidCrystal_I2C.h>

#if USE_TELEGRAM
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>
#include <ArduinoJson.h>
#endif

// ------------------------- Konfigurasi -------------------------------------
// Pin ADC untuk membaca tegangan baterai (GPIO34 hanya input, ADC1).
constexpr uint8_t PIN_BATT_ADC = 34;

// Pin relay (aktif LOW: LOW = kontak menutup = mengisi).
constexpr uint8_t PIN_RELAY = 26;

// Pin LED hijau penanda baterai penuh (aktif HIGH).
constexpr uint8_t PIN_LED_PENUH = 25;

// Pin buzzer aktif HIGH (peringatan penuh / kosong).
constexpr uint8_t PIN_BUZZER = 27;

// Pin I2C (pin default Wire ESP32, dipakai LCD).
constexpr uint8_t PIN_I2C_SDA = 21;
constexpr uint8_t PIN_I2C_SCL = 22;

// Pembagi tegangan: R1 (BAT+ ke ADC) dan R2 (ADC ke GND), dalam ohm.
// Tegangan baterai = tegangan ADC x (R1 + R2) / R2.
constexpr uint32_t RESISTOR_R1_OHM = 100000;
constexpr uint32_t RESISTOR_R2_OHM = 100000;

// Ambang tegangan baterai, dalam volt.
constexpr float TEGANGAN_PENUH_V   = 4.20f;  // relay mati (berhenti mengisi)
constexpr float TEGANGAN_ISI_LAGI_V = 4.00f; // relay nyala lagi (histeresis)
constexpr float TEGANGAN_KOSONG_V  = 3.00f;  // peringatan baterai kosong

// Jeda antar pembacaan tegangan, dalam milidetik.
constexpr uint32_t INTERVAL_BACA_MS = 1000;

// Jumlah sampel ADC yang dirata-rata tiap pembacaan (menstabilkan angka).
constexpr uint8_t JUMLAH_SAMPEL_ADC = 16;

// Jeda antar bunyi peringatan kosong, dalam milidetik.
constexpr uint32_t INTERVAL_PERINGATAN_MS = 10000;

// Alamat I2C LCD (sebagian modul memakai 0x3F).
constexpr uint8_t ALAMAT_LCD = 0x27;
constexpr uint8_t LCD_KOLOM  = 16;
constexpr uint8_t LCD_BARIS  = 2;

#if USE_TELEGRAM
// Isi dulu sebelum USE_TELEGRAM diaktifkan — jangan biarkan kosong.
const char *WIFI_SSID     = "NAMA_WIFI_KAMU";
const char *WIFI_PASSWORD = "PASSWORD_WIFI_KAMU";
const char *BOT_TOKEN     = "TOKEN_BOT_TELEGRAM_KAMU";
const char *CHAT_ID       = "CHAT_ID_KAMU";
#endif

// LCD 16x2 I2C.
LiquidCrystal_I2C lcd(ALAMAT_LCD, LCD_KOLOM, LCD_BARIS);

// Status pengisian saat ini.
enum StatusBaterai { MENGISI, PENUH, KOSONG };
StatusBaterai statusSekarang = MENGISI;

uint32_t waktuBacaTerakhirMs      = 0;  // Pencatat jadwal baca ADC
uint32_t waktuPeringatanTerakhirMs = 0; // Pencatat jadwal bunyi kosong
bool relayMenyala = true;               // Relay mulai menyala (mengisi)

// ------------------------- Pembacaan tegangan ------------------------------
// Baca ADC beberapa kali, rata-rata, ubah ke tegangan baterai.
// analogReadMilliVolts memberi milivolt yang sudah dikalibrasi;
// tegangan baterai = milivolt ADC x (R1 + R2) / R2 / 1000.
float bacaTeganganBaterai() {
  uint32_t jumlahMv = 0;
  for (uint8_t i = 0; i < JUMLAH_SAMPEL_ADC; i++) {
    jumlahMv += analogReadMilliVolts(PIN_BATT_ADC);
    delay(2);
  }
  const float teganganAdcV =
      (jumlahMv / JUMLAH_SAMPEL_ADC) / 1000.0f;
  const float faktorPembagi =
      (RESISTOR_R1_OHM + RESISTOR_R2_OHM) /
      static_cast<float>(RESISTOR_R2_OHM);
  return teganganAdcV * faktorPembagi;
}

// ------------------------- Relay + indikator -------------------------------
// Nyalakan relay (LOW = kontak menutup = arus mengisi).
void relayNyala() {
  digitalWrite(PIN_RELAY, LOW);
  digitalWrite(PIN_LED_PENUH, LOW);
  relayMenyala = true;
}

// Matikan relay (HIGH = kontak membuka = arus putus).
void relayMati() {
  digitalWrite(PIN_RELAY, HIGH);
  digitalWrite(PIN_LED_PENUH, HIGH);
  relayMenyala = false;
}

// Bunyi buzzer dua kali pendek: tanda baterai baru saja penuh.
void bunyiPenuh() {
  for (uint8_t i = 0; i < 2; i++) {
    digitalWrite(PIN_BUZZER, HIGH);
    delay(150);
    digitalWrite(PIN_BUZZER, LOW);
    delay(150);
  }
}

// Bunyi buzzer satu kali panjang: peringatan baterai kosong.
void bunyiKosong() {
  digitalWrite(PIN_BUZZER, HIGH);
  delay(500);
  digitalWrite(PIN_BUZZER, LOW);
}

#if USE_TELEGRAM
// ------------------------- Telegram (opsional) -----------------------------
WiFiClientSecure klienAman;
UniversalTelegramBot bot(BOT_TOKEN, klienAman);

// Sambungkan WiFi sekali di setup; tanpa WiFi tidak ada notifikasi.
void setupTelegram() {
  klienAman.setInsecure();
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  uint8_t percobaan = 0;
  while (WiFi.status() != WL_CONNECTED && percobaan < 20) {
    delay(500);
    percobaan++;
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("WiFi tersambung, Telegram siap.");
  } else {
    Serial.println("WiFi gagal tersambung, lanjut tanpa Telegram.");
  }
}

// Kirim satu pesan teks ke chat yang sudah diatur.
void kirimTelegram(const String &pesan) {
  if (WiFi.status() != WL_CONNECTED) {
    return;
  }
  bot.sendMessage(CHAT_ID, pesan, "");
}
#endif

// ------------------------- Tampilan LCD ------------------------------------
// Baris 1: tegangan + persen kira-kira; baris 2: status pengisian.
void tampilkanLCD(float teganganV, StatusBaterai status) {
  const int persen = constrain(
      static_cast<int>((teganganV - 3.0f) / (4.2f - 3.0f) * 100.0f),
      0, 100);

  char baris1[LCD_KOLOM + 1];
  char baris2[LCD_KOLOM + 1];
  snprintf(baris1, sizeof(baris1), "%.2fV %d%%", teganganV, persen);
  switch (status) {
    case PENUH:
      snprintf(baris2, sizeof(baris2), "PENUH - stop");
      break;
    case KOSONG:
      snprintf(baris2, sizeof(baris2), "KOSONG - isi!");
      break;
    default:
      snprintf(baris2, sizeof(baris2), "MENGISI...");
      break;
  }

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(baris1);
  lcd.setCursor(0, 1);
  lcd.print(baris2);

  Serial.print(baris1);
  Serial.print(" | ");
  Serial.println(baris2);
}

// ------------------------- Logika pengisian --------------------------------
// Tentukan status dari tegangan, dengan histeresis: relay hanya mati
// setelah mencapai PENUH, dan hanya nyala lagi setelah turun ke ISI_LAGI.
void perbaruiStatus(float teganganV) {
  StatusBaterai statusBaru = statusSekarang;

  if (teganganV <= TEGANGAN_KOSONG_V) {
    statusBaru = KOSONG;
    // Baterai kosong tetap diisi (relay menyala) supaya bisa pulih,
    // tapi buzzer memperingatkan pemakai jangan memakai bebannya.
    if (!relayMenyala) {
      relayNyala();
    }
    if (millis() - waktuPeringatanTerakhirMs >= INTERVAL_PERINGATAN_MS) {
      waktuPeringatanTerakhirMs = millis();
      bunyiKosong();
      Serial.println("Peringatan: baterai kosong, jangan dipakai!");
    }
  } else if (teganganV >= TEGANGAN_PENUH_V) {
    statusBaru = PENUH;
    if (relayMenyala) {
      relayMati();
      bunyiPenuh();
      Serial.println("Baterai penuh, relay mati (berhenti mengisi).");
#if USE_TELEGRAM
      kirimTelegram("Baterai 18650 penuh (4,20 V) - pengisian berhenti.");
#endif
    }
  } else if (teganganV <= TEGANGAN_ISI_LAGI_V) {
    statusBaru = MENGISI;
    if (!relayMenyala) {
      relayNyala();
      Serial.println("Tegangan turun, relay nyala lagi (mengisi).");
    }
  } else {
    // Di antara 4,00 V dan 4,20 V: pertahankan keadaan relay terakhir
    // (histeresis) — status ikut relay, bukan tegangan sesaat.
    statusBaru = relayMenyala ? MENGISI : PENUH;
  }

  if (statusBaru != statusSekarang) {
    statusSekarang = statusBaru;
#if USE_TELEGRAM
    if (statusBaru == KOSONG) {
      kirimTelegram("Baterai 18650 kosong (di bawah 3,00 V) - segera isi!");
    }
#endif
  }
  tampilkanLCD(teganganV, statusSekarang);
}

// ------------------------- setup / loop ------------------------------------
void setup() {
  Serial.begin(115200);
  delay(500);

  pinMode(PIN_BATT_ADC, INPUT);
  pinMode(PIN_RELAY, OUTPUT);
  pinMode(PIN_LED_PENUH, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  analogReadResolution(12);  // ADC 12-bit (0-4095)

  relayNyala();  // Mulai dalam keadaan mengisi
  digitalWrite(PIN_BUZZER, LOW);

  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  lcd.init();
  lcd.backlight();
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Pengisi 18650");
  lcd.setCursor(0, 1);
  lcd.print("TP4056 + ESP32");
  Serial.println("Pengisi baterai 18650 siap.");

#if USE_TELEGRAM
  setupTelegram();
#endif
}

void loop() {
  // Baca tegangan tiap 1 detik, tanpa delay() supaya loop tetap responsif.
  const uint32_t sekarang = millis();
  if (sekarang - waktuBacaTerakhirMs >= INTERVAL_BACA_MS) {
    waktuBacaTerakhirMs = sekarang;
    const float teganganV = bacaTeganganBaterai();
    perbaruiStatus(teganganV);
  }
}
