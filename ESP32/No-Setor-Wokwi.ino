/*
 * Mackestacionamento - No de setor (sensores + atuadores no mesmo ESP32)
 *
 * O MESMO firmware e o MESMO circuito rodam nos dois dispositivos do prototipo.
 * A chave seletora no GPIO4 define, na inicializacao, qual setor o no atende:
 *
 *   GPIO4 aberto (HIGH) -> Setor A: vagas V1 e V2, topico atuador/setorA
 *   GPIO4 em GND (LOW)  -> Setor B: vagas V3 e V4, topico atuador/setorB
 *
 * Cada no publica os eventos dos seus botoes (catraca e vagas) e assina os
 * comandos dos seus LEDs (iluminacao complementar do setor e semaforo de acesso).
 */

#include <WiFi.h>
#include <PubSubClient.h>

// ===== WI-FI (WOKWI) =====
// O ESP32 tem radio Wi-Fi 802.11 b/g/n integrado; nao ha modulo externo.
// No Wokwi, o ponto de acesso virtual "Wokwi-GUEST" (aberto, canal 6) faz a
// ponte entre o dispositivo simulado e a internet.
const char* WIFI_SSID  = "Wokwi-GUEST";
const char* WIFI_SENHA = "";
const int   WIFI_CANAL = 6;

// ===== MQTT =====
const char* MQTT_SERVIDOR = "broker.hivemq.com";
const int   MQTT_PORTA    = 1883;

const char* TOPIC_CATRACA = "Mackestacionamento/sensor/catraca";
const char* TOPIC_VAGAS   = "Mackestacionamento/sensor/vagas";
const char* TOPIC_ACESSO  = "Mackestacionamento/atuador/acesso";

// ===== PINOS (iguais nos dois nos) =====
const int PIN_SELETOR_SETOR = 4;   // chave: aberto = Setor A, GND = Setor B

const int PIN_ENTRADA = 32;        // botao: veiculo entrou
const int PIN_SAIDA   = 33;        // botao: veiculo saiu
const int PIN_VAGA_1  = 25;        // botao: 1a vaga do setor
const int PIN_VAGA_2  = 26;        // botao: 2a vaga do setor

const int PIN_LUZ_SETOR = 18;      // LED: iluminacao complementar do setor
const int PIN_VERDE     = 21;      // LED: acesso disponivel
const int PIN_VERMELHO  = 22;      // LED: estacionamento lotado

// ===== PERFIL DO SETOR =====
struct PerfilSetor {
  const char* setor;        // "A" ou "B"
  const char* dispositivo;  // identificador enviado no payload
  const char* vaga1;
  const char* vaga2;
  const char* topicoLuz;    // topico de comando da iluminacao deste setor
};

const PerfilSetor PERFIL_A = {"A", "esp32_setor_A", "V1", "V2", "Mackestacionamento/atuador/setorA"};
const PerfilSetor PERFIL_B = {"B", "esp32_setor_B", "V3", "V4", "Mackestacionamento/atuador/setorB"};
const PerfilSetor* perfil = &PERFIL_A;

// ===== BOTOES =====
struct Botao {
  int pino;
  const char* id;           // "entrada", "saida" ou o nome da vaga
  bool ehVaga;
  bool estadoVaga;          // false = livre (0), true = ocupada (1)
  int ultimoEstadoLido;
  int estadoEstavel;
  unsigned long ultimoTempoDebounce;
};

const unsigned long DEBOUNCE_MS = 30;
unsigned long sequencia = 0;       // contador incremental por dispositivo (RN-01)

Botao botoes[] = {
  {PIN_ENTRADA, "entrada", false, false, HIGH, HIGH, 0},
  {PIN_SAIDA,   "saida",   false, false, HIGH, HIGH, 0},
  {PIN_VAGA_1,  "",        true,  false, HIGH, HIGH, 0},  // id definido no setup
  {PIN_VAGA_2,  "",        true,  false, HIGH, HIGH, 0}
};
const int NUM_BOTOES = sizeof(botoes) / sizeof(botoes[0]);

// ===== ESTADO SEGURO (RN-10 / CT-07) =====
const unsigned long TIMEOUT_SEGURO_MS      = 10000;  // 10 s sem broker -> estado seguro
const unsigned long INTERVALO_RECONEXAO_MS = 3000;

unsigned long inicioDesconexao = 0;
unsigned long ultimaTentativaReconexao = 0;
bool emEstadoSeguro = false;

WiFiClient espClient;
PubSubClient client(espClient);

void conectarWiFi() {
  Serial.print("Conectando ao Wi-Fi ");
  Serial.println(WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_SENHA, WIFI_CANAL);

  while (WiFi.status() != WL_CONNECTED) {
    delay(250);
    Serial.print(".");
  }
  Serial.println("\nWi-Fi conectado! IP: " + WiFi.localIP().toString());
}

void ativarEstadoSeguro() {
  if (!emEstadoSeguro) {
    emEstadoSeguro = true;
    digitalWrite(PIN_LUZ_SETOR, HIGH);
    Serial.println("[RN-10] ALERTA: perda prolongada do broker MQTT!");
    Serial.printf("[RN-10] ESTADO SEGURO -> iluminacao do Setor %s LIGADA.\n", perfil->setor);
  }
}

// ----- Atuacao: comandos recebidos do Node-RED -----
void callback(char* topic, byte* payload, unsigned int length) {
  String msg = "";
  for (unsigned int i = 0; i < length; i++) {
    msg += (char)payload[i];
  }
  msg.trim();
  msg.toUpperCase();

  String topico = String(topic);

  if (topico == perfil->topicoLuz) {
    bool ligar = (msg == "1" || msg == "ON" || msg == "TRUE");
    digitalWrite(PIN_LUZ_SETOR, ligar ? HIGH : LOW);
    Serial.printf("[LED] Setor %s -> %s\n", perfil->setor, ligar ? "LIGADO" : "DESLIGADO");
  }
  else if (topico == TOPIC_ACESSO) {
    if (msg == "LOTADO") {
      digitalWrite(PIN_VERDE, LOW);
      digitalWrite(PIN_VERMELHO, HIGH);
      Serial.println("[LED] Acesso -> LOTADO (vermelho ligado)");
    } else if (msg == "LIVRE" || msg == "DISPONIVEL") {
      digitalWrite(PIN_VERDE, HIGH);
      digitalWrite(PIN_VERMELHO, LOW);
      Serial.println("[LED] Acesso -> LIVRE (verde ligado)");
    }
  }
}

void tentarConectarMQTT() {
  Serial.print("Conectando ao broker MQTT...");
  String clientId = "Mack_Setor" + String(perfil->setor) + "_" + String(random(0xffff), HEX);

  if (client.connect(clientId.c_str())) {
    Serial.println(" conectado!");
    emEstadoSeguro = false;
    inicioDesconexao = 0;

    client.subscribe(perfil->topicoLuz);
    client.subscribe(TOPIC_ACESSO);
    Serial.println("Topicos assinados. Aguardando comandos...");
  } else {
    Serial.printf(" falhou (rc=%d).\n", client.state());
  }
}

// ----- Sensoriamento: eventos dos botoes -----
void publicarEvento(Botao &b) {
  if (!client.connected()) {
    Serial.printf("[MQTT] Sem broker: evento '%s' descartado.\n", b.id);
    return;
  }

  sequencia++;
  char payload[200];

  if (b.ehVaga) {
    b.estadoVaga = !b.estadoVaga;
    snprintf(payload, sizeof(payload),
      "{\"dispositivo\":\"%s\",\"tipo_evento\":\"mudanca_vaga\",\"vaga\":\"%s\",\"setor\":\"%s\",\"estado\":%d,\"sequencia\":%lu}",
      perfil->dispositivo, b.id, perfil->setor, b.estadoVaga ? 1 : 0, sequencia);
    client.publish(TOPIC_VAGAS, payload);
    Serial.printf("[MQTT] %s -> %s\n", TOPIC_VAGAS, payload);
  } else {
    snprintf(payload, sizeof(payload),
      "{\"dispositivo\":\"%s\",\"tipo_evento\":\"%s\",\"vaga\":null,\"estado\":1,\"sequencia\":%lu}",
      perfil->dispositivo, b.id, sequencia);
    client.publish(TOPIC_CATRACA, payload);
    Serial.printf("[MQTT] %s -> %s\n", TOPIC_CATRACA, payload);
  }
}

void lerBotoes() {
  for (int i = 0; i < NUM_BOTOES; i++) {
    int leitura = digitalRead(botoes[i].pino);

    if (leitura != botoes[i].ultimoEstadoLido) {
      botoes[i].ultimoTempoDebounce = millis();
    }

    if ((millis() - botoes[i].ultimoTempoDebounce) > DEBOUNCE_MS) {
      if (leitura != botoes[i].estadoEstavel) {
        botoes[i].estadoEstavel = leitura;
        if (botoes[i].estadoEstavel == LOW) {   // pressionado (INPUT_PULLUP)
          publicarEvento(botoes[i]);
        }
      }
    }
    botoes[i].ultimoEstadoLido = leitura;
  }
}

void setup() {
  Serial.begin(115200);
  randomSeed(micros());

  // Define o setor deste no pela chave seletora
  pinMode(PIN_SELETOR_SETOR, INPUT_PULLUP);
  delay(10);
  perfil = (digitalRead(PIN_SELETOR_SETOR) == LOW) ? &PERFIL_B : &PERFIL_A;
  botoes[2].id = perfil->vaga1;
  botoes[3].id = perfil->vaga2;
  Serial.printf("\n=== No do Setor %s (%s) | vagas %s e %s ===\n",
                perfil->setor, perfil->dispositivo, perfil->vaga1, perfil->vaga2);

  for (int i = 0; i < NUM_BOTOES; i++) {
    pinMode(botoes[i].pino, INPUT_PULLUP);
  }

  pinMode(PIN_LUZ_SETOR, OUTPUT);
  pinMode(PIN_VERDE, OUTPUT);
  pinMode(PIN_VERMELHO, OUTPUT);

  // Estado inicial: iluminacao complementar desligada e acesso livre
  digitalWrite(PIN_LUZ_SETOR, LOW);
  digitalWrite(PIN_VERDE, HIGH);
  digitalWrite(PIN_VERMELHO, LOW);

  conectarWiFi();
  client.setServer(MQTT_SERVIDOR, MQTT_PORTA);
  client.setKeepAlive(120);
  client.setCallback(callback);
}

void loop() {
  if (!client.connected()) {
    unsigned long agora = millis();

    if (inicioDesconexao == 0) {
      inicioDesconexao = agora;
    }

    // Mais de 10 s sem broker: aplica a RN-10
    if ((agora - inicioDesconexao) >= TIMEOUT_SEGURO_MS) {
      ativarEstadoSeguro();
    }

    // Tenta reconectar a cada 3 s sem travar a leitura dos botoes
    if (ultimaTentativaReconexao == 0 || (agora - ultimaTentativaReconexao) >= INTERVALO_RECONEXAO_MS) {
      ultimaTentativaReconexao = agora;
      if (WiFi.status() == WL_CONNECTED) {
        tentarConectarMQTT();
      } else {
        Serial.println("Wi-Fi desconectado; aguardando reconexao...");
      }
    }
  } else {
    client.loop();
  }

  lerBotoes();
}
