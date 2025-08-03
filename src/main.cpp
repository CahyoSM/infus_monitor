
#define BLYNK_TEMPLATE_ID "TMPL6LEcg7rdc"
#define BLYNK_TEMPLATE_NAME "droplet"
#define BLYNK_AUTH_TOKEN "4N1MSoZij0N_NhHUXbFENxsHpxHgZpPU"
/*
if (temperature > 35)
{
  Blynk.logEvent("event_code", String("High TemperatureDetected! Tº: ") + temp);
}
*/
/*
ToDo
1. Hitung TPM infus => digital input
2. setiap 20 detik perbarui data load => Tare LoadCell => Steady => Gantungkan Infus
3. Setiap Menit Perbarui Data tetes
4. Alarm Infus Habis / < data yang ditentukan
5. Alarm tidak ada tetes dalam 10 detik
*/

#include <Arduino.h>
#include <WiFi.h>
#include <LiquidCrystal_I2C.h>
#include "HX711.h"
#include "BlynkSimpleEsp32.h"
#include "WiFiManager.h"

//==========LCD=============
LiquidCrystal_I2C lcd(0x27, 16, 2);
//==========================

//========Loadcell============
#define minimum_load 120
#define time_check_droplet 10

const int LOADCELL_1_DOUT_PIN = 25;
const int LOADCELL_1_SCK_PIN = 26;

const int LOADCELL_2_DOUT_PIN = 12;
const int LOADCELL_2_SCK_PIN = 13;

long calibration_factor_1 = 1085; // left
long calibration_factor_2 = 1103; // right

HX711 scale_1;
HX711 scale_2;

long reading_load;
long last_reading_load;

// long load_value_1;
// long load_value_2;

long loadValue[2];

//============================

//============Infrared========
/* fungsi
millis 10 detik untuk cek tetes dan jumlah 6 untuk update data
--
0. hitung tetes per menit
1. alarm ketika tidak ada tetes selama 10 detik
  jadi setiap sepuluh detik cek berapa total tetes, dan bandingkan dengan sebelumnya
  ketika tidak sama lanjut, ketika sama kirim sinyal ke blynk.
  jika sama update data tetes dan restart timer 10 detik.
*/

unsigned int counterMinute ;

const int INFRA_PIN_1 = 18;
const int INFRA_PIN_2 = 19;

unsigned int PresentDrop[2];
unsigned int lastDrop[2];
unsigned int dropWarningCounter[2];
unsigned int TPM[2];
unsigned long milis_drop_prev;

//============================

//======WiFi&blynk==============
const char *ssid = "coba_cobs";
const char *pass = "qwerty123";
unsigned long millis_blynk = 0;

//==============================
void IRAM_ATTR infus_detect_1()
{
  PresentDrop[0]++;
  detachInterrupt(INFRA_PIN_1);
}
void IRAM_ATTR infus_detect_2()
{
  PresentDrop[1]++;
  detachInterrupt(INFRA_PIN_2);
}
//-------------------------------------------------------------------------
void send_data_to_blynk()
{
  Blynk.virtualWrite(V1, loadValue[0]);   // Load_counter 1
  Blynk.virtualWrite(V2, loadValue[1]);   // Load_Counter 2
  Blynk.virtualWrite(V3, TPM[0]); // TPM_1
  Blynk.virtualWrite(V4, TPM[1]); // TPM_2
}
//-------------------------------------------------------------------------
void lcd_init()
{
  lcd.init();
  lcd.backlight();
  lcd.setCursor(3, 0);
  lcd.print("System Start");
  delay(2000);
  lcd.clear();
}
//-------------------------------------------------------------------------
void loadcell_init()
{
  scale_1.begin(LOADCELL_1_DOUT_PIN, LOADCELL_1_SCK_PIN);
  scale_2.begin(LOADCELL_2_DOUT_PIN, LOADCELL_2_SCK_PIN);
}

void calibrate_load_cell(HX711 &scale, double calibration_factor)
{

  scale.set_scale(); // masukan faktor kalibrasi
}

void get_calibration_value(HX711 &scale)
{
  if (scale.is_ready())
  {
    scale.set_scale();
    scale.tare();
    double reading = scale.get_units(10);
    Serial.println("Nilai Raw Calibration: " + String(reading));
    // hasil dari raw calibration harus dibagi dengan nilai berat barang yang sudah diketahui bebanya
    // untuk menjadi set scale
  }
}

long get_load(HX711 &scale)
{
  if (scale.wait_ready_timeout(1000))
  {
    if (reading_load != last_reading_load)
    {
      reading_load = scale.get_value(10); // mengambil rata-rata 10 ADC
      last_reading_load = reading_load;
      return reading_load;
    }
  }
  else
  {
    Serial.println("HX711 not found.");
  }
  return last_reading_load;
}

void wifi_init()
{
  WiFi.begin(ssid, pass);
  if (WiFi.status() != WL_CONNECTED)
  {
    Serial.println("WiFi Not Connected");
  }
  else
  {
    Serial.println("WiFi Connected");
  }
}

void print_lcd()
{
  lcd.setCursor(0, 0);
  lcd.print("TPM1:" + String(PresentDrop[0]));
  lcd.setCursor(8, 0);
  lcd.print("|");
  lcd.setCursor(9, 0);
  lcd.print("W1:" + String(loadValue[0]));
  lcd.setCursor(0, 1);
  lcd.print("TPM2:" + String(PresentDrop[1]));
  lcd.setCursor(8, 1);
  lcd.print("|");
  lcd.setCursor(9, 1);
  lcd.print("W2:" + String(loadValue[1]));
}

void send_droplet_alarm(unsigned int deviceNum, String eventName)
{
  if (dropWarningCounter[deviceNum] == time_check_droplet)
  {
    if (PresentDrop[deviceNum] == lastDrop[deviceNum])
    {
      Blynk.logEvent(eventName);
      Serial.println(String(eventName));
    }
    lastDrop[deviceNum] = PresentDrop[deviceNum];
    dropWarningCounter[deviceNum] = 0;
  }
}

void send_load_alrm(unsigned int deviceNum, String eventName){
  if (loadValue[deviceNum] <= minimum_load){
    Serial.println("Berat Infus : "+String(deviceNum)+ "dibawah ambang minimum");
    Blynk.logEvent(eventName);
  }
}

unsigned long millis_reset;
unsigned long millis_print;

//=========================================================================
void setup()
{
  Serial.begin(115200);
  lcd_init();
  loadcell_init();
  // wifi_init();
  calibrate_load_cell(scale_1, calibration_factor_1);
  calibrate_load_cell(scale_2, calibration_factor_2);


  scale_1.tare();
  scale_2.tare(); // membuat nilai load jadi 0, jadi ketika start ambil semua beban yang ada pada loadcell

  Blynk.begin(BLYNK_AUTH_TOKEN, "coba_cobs", "qwerty123");

  //============================================
  pinMode(INFRA_PIN_1, INPUT_PULLUP);
  pinMode(INFRA_PIN_2, INPUT_PULLUP);

  attachInterrupt(INFRA_PIN_1, infus_detect_1, RISING);
  attachInterrupt(INFRA_PIN_2, infus_detect_2, RISING);

  millis_reset = millis();
  millis_print = millis();
  // millis_send_data = millis();
}
//=========================================================================
void loop()
{

  if (millis() - millis_reset >= 200)
  {
    attachInterrupt(INFRA_PIN_1, infus_detect_1, RISING);
    attachInterrupt(INFRA_PIN_2, infus_detect_2, RISING);
    millis_reset = millis();
  }

  if (millis() - millis_print >= 1000)
  {
    Serial.print("detect droplet 1: ");
    Serial.println(PresentDrop[0]);
    Serial.print("detect droplet 2: ");
    Serial.println(PresentDrop[1]);

    loadValue[0] = round(get_load(scale_1));
    loadValue[1] = round(get_load(scale_2));

    send_load_alrm(0,"load_alarm_1");
    send_load_alrm(1,"load_alarm_2");

    dropWarningCounter[0] += 1;
    dropWarningCounter[1] += 1;

    send_droplet_alarm(0, "tpm_event_1");
    send_droplet_alarm(1, "tpm_event_2");

    print_lcd();
    send_data_to_blynk();
    
    if (counterMinute==60){
      //Semenit nih, lanjutkan proses TPM
      //ketika belum satu menit maka yang ditampilkan adalah realtime, sedangkan ketika lebih satu menit yang ditampilkan
      counterMinute = 0;
      TPM[0] = PresentDrop[0];
      TPM[1] = PresentDrop[1];
      PresentDrop[0],PresentDrop[1] = 0;
    }
    counterMinute +=1;


    millis_print = millis();
  }
}
