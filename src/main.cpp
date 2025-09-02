#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <stdlib.h>

#include "data.h"
#include "Settings.h"

#include <UbiConstants.h>
#include <UbiTypes.h>
#include <UbidotsEsp32Mqtt.h>

#include <TFT_eSPI.h>
#include "DHT.h"

#define DHTPIN 13
#define DHTTYPE DHT11

#define BUTTON_LEFT 0        // btn activo en bajo
#define LONG_PRESS_TIME 3000 // 3000 milis = 3s

WebServer server(80);

Settings settings;
int lastState = LOW; // para el btn
int currentState;    // the current reading from the input pin
unsigned long pressedTime = 0;
unsigned long releasedTime = 0;

const char *UBIDOTS_TOKEN = "BBUS-LF1aSsKDGGtkAJL3OWuRm6lS0ch7To";
const char *DEVICE_LABEL = "sensor";
const char *VARIABLE_LABEL1 = "temp";
const char *VARIABLE_LABEL2 = "hum";
const char *VARIABLE_LABEL3 = "var1";

const int ledPin = 32;
const int PUBLISH_FREQUENCY = 3000;

unsigned long timer = 0;
unsigned long t0 = 0;
unsigned long t1 = 0;
unsigned long intervalo = 1000;
bool RED = false;

TFT_eSPI tft = TFT_eSPI();
DHT dht(DHTPIN, DHTTYPE);
Ubidots ubidots(UBIDOTS_TOKEN);

void load404();
void loadIndex();
void loadFunctionsJS();
void restartESP();
void saveSettings();
bool is_STA_mode();
void AP_mode_onRst();
void STA_mode_onRst();
void detect_long_press();

void callback(char *topic, byte *payload, unsigned int length)
{

  pinMode(ledPin, OUTPUT);
  tft.drawCircle(30, 120, 8, TFT_WHITE);
  tft.drawCircle(10, 120, 8, TFT_WHITE);

  Serial.print("Message arrived [");
  Serial.print(topic);
  Serial.print("] ");
  for (int i = 0; i < length; i++)
  {
    Serial.print((char)payload[i]);

    if ((char)payload[0] == '1')
    {

      digitalWrite(ledPin, HIGH);
      tft.fillCircle(10, 120, 7, TFT_GREEN);
      tft.fillCircle(30, 120, 7, TFT_BLACK);
    }
    else
    {

      digitalWrite(ledPin, LOW);
      tft.fillCircle(30, 120, 7, TFT_RED);
      tft.fillCircle(10, 120, 7, TFT_BLACK);
    }
  }

  Serial.println();
}

// Rutina para iniciar en modo AP (Access Point) "Servidor"
void startAP()
{
  WiFi.disconnect();
  delay(19);
  Serial.println("Starting WiFi Access Point (AP)");
  WiFi.softAP("Bitas_PJ", "Bitas0828");
  IPAddress IP = WiFi.softAPIP();
  Serial.print("AP IP address: ");
  Serial.println(IP);
}

// Rutina para iniciar en modo STA (Station) "Cliente"
void start_STA_client()
{
  WiFi.softAPdisconnect(true);
  WiFi.disconnect();
  delay(100);
  Serial.println("Starting WiFi Station Mode");
  WiFi.begin((const char *)settings.ssid.c_str(), (const char *)settings.password.c_str());
  WiFi.mode(WIFI_STA);

  int cnt = 0;
  while (WiFi.status() != WL_CONNECTED)
  {
    delay(500);
    // Serial.print(".");
    if (cnt == 100) // Si después de 100 intentos no se conecta, vuelve a modo AP
      AP_mode_onRst();
    cnt++;
    Serial.println("attempt # " + (String)cnt);
  }

  WiFi.setAutoReconnect(true);
  Serial.println(F("WiFi connected"));
  Serial.println(F("IP address: "));
  Serial.println(WiFi.localIP());
  pressedTime = millis();
  // Rutinas de Ubidots
}

void setup()
{

  Serial.begin(115200);
  delay(2000);

  EEPROM.begin(4096);                 // Se inicializa la EEPROM con su tamaño max 4KB
  pinMode(BUTTON_LEFT, INPUT_PULLUP); // btn activo en bajo

  // settings.reset();
  settings.load(); // se carga SSID y PWD guardados en EEPROM
  settings.info(); // ... y se visualizan

  Serial.println("");
  Serial.println("starting...");

  if (is_STA_mode())
  {
    tft.init();
    tft.setRotation(1);
    tft.fillScreen(TFT_BLACK);
    tft.setTextColor(TFT_GREEN);
    tft.drawString("Inicializando Sensor", 60, 60, 2);
    dht.begin();

    delay(3500);
    tft.fillScreen(TFT_BLACK);

    ubidots.setCallback(callback);
    ubidots.setup();
    ubidots.subscribeLastValue(DEVICE_LABEL, VARIABLE_LABEL3);

    start_STA_client();
  }
  else // Modo Access Point & WebServer
  {
    startAP();

    /* ========== Modo Web Server ========== */

    /* HTML sites */
    server.onNotFound(load404);

    server.on("/", loadIndex);
    server.on("/index.html", loadIndex);
    server.on("/functions.js", loadFunctionsJS);

    /* JSON */
    server.on("/settingsSave.json", saveSettings);
    server.on("/restartESP.json", restartESP);

    server.begin();
    Serial.println("HTTP server started");

    tft.init();
    tft.setRotation(1);
    tft.fillScreen(TFT_BLACK);
    tft.setTextColor(TFT_GREEN);
    tft.drawString("Conectarse a una RED Wifi", 40, 60, 2);
  }
}

void loop()
{
  if (is_STA_mode()) // Rutina para modo Station (cliente Ubidots)
  {

    unsigned long tActual = millis();
    unsigned long tActual2 = millis();

    if (!ubidots.connected())
    {
      ubidots.reconnect();
      ubidots.setCallback(callback);
      ubidots.subscribeLastValue(DEVICE_LABEL, VARIABLE_LABEL3);
    }

    if (tActual2 - timer > PUBLISH_FREQUENCY)
    {
      float h = dht.readHumidity();
      float t = dht.readTemperature();
      ubidots.add(VARIABLE_LABEL1, t);
      ubidots.add(VARIABLE_LABEL2, h);
      ubidots.publish(DEVICE_LABEL);

      timer = tActual2;
      RED = true;
    }

    if (RED && tActual - t0 >= intervalo)
    {
      t0 = tActual;

      float h = dht.readHumidity();
      float t = dht.readTemperature();
      float Rellenot = map(t, 0, 50, 0, 235);
      float Rellenoh = map(h, 0, 100, 0, 28);

      if (isnan(h) || isnan(t))
      {
        tft.fillScreen(TFT_BLACK);
        tft.setTextColor(TFT_GREEN);
        tft.drawString("Fallo en la lectura de datos!", 30, 60, 2);
        delay(5000);
        tft.fillScreen(TFT_BLACK);
        return;
      }

      tft.drawRoundRect(5, 5, 235, 50, 10, TFT_WHITE);

      tft.setTextColor(TFT_WHITE);
      tft.drawChar('|', 6, 45, 2);
      tft.drawNumber(0, 6, 60, 1);
      tft.setTextColor(TFT_WHITE);
      tft.drawChar('|', 24, 45, 2);
      tft.drawNumber(5, 24, 60, 1);
      tft.setTextColor(TFT_WHITE);
      tft.drawChar('|', 48, 45, 2);
      tft.drawNumber(10, 43, 60, 1);
      tft.setTextColor(TFT_WHITE);
      tft.drawChar('|', 72, 45, 2);
      tft.drawNumber(15, 67, 60, 1);
      tft.setTextColor(TFT_WHITE);
      tft.drawChar('|', 96, 45, 2);
      tft.drawNumber(20, 91, 60, 1);
      tft.setTextColor(TFT_WHITE);
      tft.drawChar('|', 120, 45, 2);
      tft.drawNumber(25, 115, 60, 1);
      tft.setTextColor(TFT_WHITE);
      tft.drawChar('|', 144, 45, 2);
      tft.drawNumber(30, 139, 60, 1);
      tft.setTextColor(TFT_WHITE);
      tft.drawChar('|', 168, 45, 2);
      tft.drawNumber(35, 163, 60, 1);
      tft.setTextColor(TFT_WHITE);
      tft.drawChar('|', 192, 45, 2);
      tft.drawNumber(40, 187, 60, 1);
      tft.setTextColor(TFT_WHITE);
      tft.drawChar('|', 216, 45, 2);
      tft.drawNumber(45, 211, 60, 1);
      tft.setTextColor(TFT_WHITE);
      tft.drawChar('|', 234, 45, 2);
      tft.drawNumber(50, 228, 60, 1);

      tft.fillRoundRect(6, 6, 233, 48, 9, TFT_BLACK);
      tft.fillRoundRect(6, 6, Rellenot, 48, 9, TFT_RED);
      tft.drawString("Temperatura:", 10, 84, 2);
      tft.setTextColor(TFT_WHITE, TFT_BLACK);
      tft.drawFloat(t, 2, 91, 84, 2);

      tft.drawCircle(220, 98, 8, TFT_WHITE);
      tft.drawTriangle(212, 98, 228, 98, 220, 78, TFT_WHITE);
      tft.fillCircle(220, 98, 7, TFT_BLACK);
      tft.fillTriangle(212, 98, 228, 98, 220, 79, TFT_BLACK);
      tft.drawString("Humedad", 198, 108, 1);

      tft.fillCircle(220, 98, 7, TFT_BLACK);
      tft.fillTriangle(212, 98, 228, 98, 220, 79, TFT_BLACK);

      // Se desarrolla un ciclo que permite el llenado de color del fondo de la gota de humedad en el tft, que dependiendo del porcentaje de humedad
      // y la gota, solo se rellena el interior de la gota hasta el nivel de humedad actual.
      int Yinicial = 106 - Rellenoh;
      for (int y = 106; y >= Yinicial; y--)
      {

        if (y >= 98)
        {

          int dy = y - 98;
          int dx = sqrt(64 - dy * dy);
          tft.drawFastHLine(220 - dx, y, 2 * dx, TFT_BLUE);
        }
        else
        { // Para la gota en su parte superior,

          float proporcion = float(98 - y) / float(20);
          int ancho = 8 * (1 - proporcion);
          tft.drawFastHLine(220 - ancho, y, 2 * ancho, TFT_BLUE);
        }
      }

      tft.setTextColor(TFT_WHITE, TFT_BLACK);
      tft.drawFloat(h, 2, 162, 84, 2);
      tft.drawChar('%', 200, 84, 2);

      RED = false;
    }

    ubidots.loop();
  }
  else
  { // rutina para AP + WebServer
    server.handleClient();
  }
  delay(10);
  detect_long_press();
}

// funciones para responder al cliente desde el webserver:
// load404(), loadIndex(), loadFunctionsJS(), restartESP(), saveSettings()

void load404()
{
  server.send(200, "text/html", data_get404());
}

void loadIndex()
{
  server.send(200, "text/html", data_getIndexHTML());
}

void loadFunctionsJS()
{
  server.send(200, "text/javascript", data_getFunctionsJS());
}

void restartESP()
{
  server.send(200, "text/json", "true");
  ESP.restart();
}

void saveSettings()
{
  if (server.hasArg("ssid"))
    settings.ssid = server.arg("ssid");
  if (server.hasArg("password"))
    settings.password = server.arg("password");

  settings.save();
  server.send(200, "text/json", "true");
  STA_mode_onRst();
}

// Rutina para verificar si ya se guardó SSID y PWD del cliente
// is_STA_mode retorna true si ya se guardaron
bool is_STA_mode()
{
  if (EEPROM.read(flagAdr))
    return true;
  else
    return false;
}

void AP_mode_onRst()
{
  EEPROM.write(flagAdr, 0);
  EEPROM.commit();
  delay(100);
  ESP.restart();
}

void STA_mode_onRst()
{
  EEPROM.write(flagAdr, 1);
  EEPROM.commit();
  delay(100);
  ESP.restart();
}

void detect_long_press()
{
  // read the state of the switch/button:
  currentState = digitalRead(BUTTON_LEFT);

  if (lastState == HIGH && currentState == LOW) // button is pressed
    pressedTime = millis();
  else if (lastState == LOW && currentState == HIGH)
  { // button is released
    releasedTime = millis();

    // Serial.println("releasedtime" + (String)releasedTime);
    // Serial.println("pressedtime" + (String)pressedTime);

    long pressDuration = releasedTime - pressedTime;

    if (pressDuration > LONG_PRESS_TIME)
    {
      Serial.println("(Hard reset) returning to AP mode");
      delay(500);
      AP_mode_onRst();
    }
  }

  // save the the last state
  lastState = currentState;
}