const char* DEVICE_ID = "esp32_vagas_01";
#include <WiFi.h>
#include <PubSubClient.h>

WiFiClient rede;
PubSubClient mqtt(rede);
const char* TOPIC_STATUS = "Mackestacionamento/andar/ocupadas";
uint32_t tentativa = -3000U;
unsigned long sequencia = 0;

void receber(char* topico, byte* dados, unsigned int tamanho);
bool assinar();

void iniciarRede() {
  WiFi.setAutoReconnect(true);
  WiFi.begin("Wokwi-GUEST", "", 6);
  mqtt.setServer("broker.hivemq.com", 1883);
  mqtt.setSocketTimeout(2);
  mqtt.setCallback(receber);
}

bool conectar() {
  if (mqtt.connected()) return mqtt.loop();
  if (WiFi.status() != WL_CONNECTED || millis() - tentativa < 3000) return false;
  tentativa = millis();
  char id[40];
  snprintf(id, sizeof(id), "%s-%08lx", DEVICE_ID, (unsigned long)(uint32_t)ESP.getEfuseMac());
  if (!mqtt.connect(id) || !assinar()) {
    mqtt.disconnect();
    return false;
  }
  Serial.println("[MQTT] Conectado.");
  return true;
}

const char* EVENTOS = "Mackestacionamento/sensor/vagas";
const char* SETOR_A = "Mackestacionamento/atuador/setorA";
const char* SETOR_B = "Mackestacionamento/atuador/setorB";
const int RELE_A = 18;
const int RELE_B = 19;
const int PINOS[] = {25, 26, 27, 14};
bool publicada[4] = {};
bool ocupada[4] = {};
bool leitura[4] = {};
uint32_t mudouEm[4] = {};
uint32_t ultimaConexao = 0;
uint32_t ultimoStatus = -2000U;

bool assinar() {
  return mqtt.subscribe(SETOR_A) && mqtt.subscribe(SETOR_B);
}

void receber(char* topico, byte* dados, unsigned int tamanho) {
  String valor;
  for (unsigned int i = 0; i < tamanho; ++i) valor += (char)dados[i];
  valor.trim();
  valor.toUpperCase();
  const bool ligar = valor == "1" || valor == "ON" || valor == "TRUE";
  const bool desligar = valor == "0" || valor == "OFF" || valor == "FALSE";
  if (ligar || desligar) {
    digitalWrite(strcmp(topico, SETOR_A) == 0 ? RELE_A : RELE_B, ligar ? LOW : HIGH);
  }
}

void setup() {
  Serial.begin(115200);
  for (int pino : PINOS) pinMode(pino, INPUT_PULLUP);
  pinMode(RELE_A, OUTPUT);
  pinMode(RELE_B, OUTPUT);
  digitalWrite(RELE_A, HIGH);
  digitalWrite(RELE_B, HIGH);
  iniciarRede();
  ultimaConexao = millis();
}

void loop() {
  const bool conectado = conectar();
  const uint32_t agora = millis();
  if (conectado) {
    ultimaConexao = agora;
  } else if (agora - ultimaConexao >= 10000) {
    digitalWrite(RELE_A, LOW);
    digitalWrite(RELE_B, LOW);
  }

  unsigned total = 0;
  bool mudou = false;
  for (int i = 0; i < 4; ++i) {
    const bool atual = digitalRead(PINOS[i]) == LOW;
    if (atual != leitura[i]) {
      leitura[i] = atual;
      mudouEm[i] = agora;
    }
    if (agora - mudouEm[i] >= 30 && ocupada[i] != atual) {
      ocupada[i] = atual;
      mudou = true;
    }
    total += ocupada[i];
    if (conectado && ocupada[i] != publicada[i]) {
      char json[180];
      snprintf(json, sizeof(json),
        "{\"dispositivo\":\"%s\",\"tipo_evento\":\"mudanca_vaga\",\"vaga\":\"V%d\",\"setor\":\"%c\",\"estado\":%d,\"sequencia\":%lu}",
        DEVICE_ID, i + 1, i < 2 ? 'A' : 'B', (int)ocupada[i], sequencia + 1);
      if (mqtt.publish(EVENTOS, json)) {
        ++sequencia;
        publicada[i] = ocupada[i];
        Serial.println(json);
      }
    }
  }
  if (conectado && (mudou || agora - ultimoStatus >= 2000)) {
    char valor[2] = {char('0' + total), '\0'};
    if (mqtt.publish(TOPIC_STATUS, valor, true)) ultimoStatus = agora;;
  }
}
