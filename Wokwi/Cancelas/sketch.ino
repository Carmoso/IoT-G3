#include <WiFi.h>
#include <PubSubClient.h>
#include <ESP32Servo.h>

const char* DEVICE_ID = "esp32_cancelas_01";
const char* TOPIC_STATUS = "Mackestacionamento/andar/ocupadas";
const char* EVENTOS = "Mackestacionamento/sensor/catraca";
const int RELE_SINALIZACAO = 21;
const uint32_t ABERTURA_MS = 3000;

WiFiClient rede;
PubSubClient mqtt(rede);
uint32_t tentativa = -3000U;
unsigned long sequencia = 0;
int ocupadas = -1;
uint32_t ultimoStatus = 0;

struct Cancela {
  int botao;
  int sinal;
  const char* evento;
  Servo servo;
  bool aberta = false;
  int leitura = HIGH;
  int estavel = HIGH;
  uint32_t mudouEm = 0;
  uint32_t abriuEm = 0;

  Cancela(int pinoBotao, int pinoServo, const char* tipo)
      : botao(pinoBotao), sinal(pinoServo), evento(tipo) {}
};

void receber(char* topico, byte* dados, unsigned int tamanho);
bool assinar();
void operar(Cancela& cancela, bool liberar, bool conectado, uint32_t agora);

Cancela entrada(32, 25, "entrada");
Cancela saida(33, 26, "saida");

void iniciarRede() {
  WiFi.setAutoReconnect(true);
  WiFi.begin("Wokwi-GUEST", "", 6);
  mqtt.setServer("broker.hivemq.com", 1883);
  mqtt.setSocketTimeout(2);
  mqtt.setCallback(receber);
  mqtt.setKeepAlive(60);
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

bool assinar() {
  ocupadas = -1;
  return mqtt.subscribe(TOPIC_STATUS);
}

void receber(char* topico, byte* dados, unsigned int tamanho) {
  if (strcmp(topico, TOPIC_STATUS) == 0 && tamanho == 1 && dados[0] >= '0' && dados[0] <= '4') {
    ocupadas = dados[0] - '0';
    ultimoStatus = millis();
    Serial.printf("[STATUS] Ocupadas: %d\n", ocupadas);
  }
}

void operar(Cancela& cancela, bool liberar, bool conectado, uint32_t agora) {
  if (cancela.aberta && agora - cancela.abriuEm >= ABERTURA_MS) {
    cancela.servo.write(0);
    cancela.aberta = false;
  }
  const int atual = digitalRead(cancela.botao);
  if (atual != cancela.leitura) {
    cancela.leitura = atual;
    cancela.mudouEm = agora;
  }
  if (atual == cancela.estavel || agora - cancela.mudouEm < 30) return;
  cancela.estavel = atual;
  if (atual != LOW || cancela.aberta || !liberar) return;

  cancela.servo.write(90);
  cancela.aberta = true;
  cancela.abriuEm = agora;
  Serial.printf("Cancela de %s aberta.\n", cancela.evento);
  if (conectado) {
    char json[150];
    snprintf(json, sizeof(json),
      "{\"dispositivo\":\"%s\",\"tipo_evento\":\"%s\",\"vaga\":null,\"estado\":1,\"sequencia\":%lu}",
      DEVICE_ID, cancela.evento, sequencia + 1);
    if (mqtt.publish(EVENTOS, json)) ++sequencia;
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(RELE_SINALIZACAO, OUTPUT);
  digitalWrite(RELE_SINALIZACAO, HIGH);
  for (Cancela* cancela : {&entrada, &saida}) {
    pinMode(cancela->botao, INPUT_PULLUP);
    cancela->servo.attach(cancela->sinal);
    cancela->servo.write(0);
  }
  iniciarRede();
}

void loop() {
  const bool conectado = conectar();
  const uint32_t agora = millis();
  const bool statusValido = conectado && ocupadas >= 0 && agora - ultimoStatus < 7000;
  const bool temVaga = statusValido && ocupadas < 4;
  // No módulo NPN do Wokwi, LOW conecta COM ao contato NO (verde).
  digitalWrite(RELE_SINALIZACAO, temVaga ? LOW : HIGH);
  operar(entrada, temVaga, conectado, agora);
  operar(saida, true, conectado, agora);
}
