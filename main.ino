#include <Arduino.h>
#include <ArduinoJson.h>
#include <ESP8266WiFi.h>
#include <PubSubClient.h>

// =========================
// Configuração de rede e MQTT
// =========================
// Preencha com a rede Wi-Fi do ambiente de testes/aula.
const char *WIFI_SSID = "REDE";
const char *WIFI_PASSWORD = "SENHA";
// Endereço do broker MQTT (pode ser local ou público).
const char *MQTT_HOST = "test.mosquitto.org";
const int MQTT_PORT = 1883;

// Identificador único deste cliente/jogador no broker.
const char *CLIENT_ID = "NomePlayer";

// Tópicos MQTT usados neste firmware.
const char *TOPIC_SEQUENCE = "game/sequence";
const char *TOPIC_ACTION = "game/action";

// =========================
// Mapeamento de pinos (Wemos D1 R2)
// =========================
// Observação de hardware:
// - Botões ficaram em D1/D2/D5 por serem pinos "seguros" para entrada no boot.
// - D3 (GPIO0) é pino de boot strap: se estiver em LOW ao ligar/resetar, o ESP entra em modo de gravação.
//   Por isso D3 NÃO é seguro para botão neste projeto e foi usado apenas como saída de LED.
const int BTN_A = D1;
const int BTN_B = D2;
const int BTN_C = D5;

const int LED_A = D6;
const int LED_B = D7;
const int LED_C = D3;

WiFiClient wifiClient;
PubSubClient mqttClient(wifiClient);

// =========================
// Estado da rodada no cliente
// =========================
// sequenceBuffer guarda a sequência recebida do servidor (ex.: "ABCAB").
char sequenceBuffer[64];
int sequenceLength = 0;
// Número da rodada atual (vindo do servidor).
int currentRound = 0;
// Tempo máximo para o jogador responder nesta rodada (rodada + 2).
int currentRoundTimeLimitSec = 0;
// true enquanto o cliente está aceitando botões do jogador.
bool acceptingInput = false;
// Timestamp (millis) de quando começou a janela de entrada do jogador.
unsigned long roundStartMs = 0;
// Usado para detectar "borda de descida" no botão (aperto real).
bool lastButtonState[3] = {HIGH, HIGH, HIGH};

// Vetores para facilitar loops de leitura/escrita sem repetir código.
int buttonPins[3] = {BTN_A, BTN_B, BTN_C};
int ledPins[3] = {LED_A, LED_B, LED_C};
char letters[3] = {'A', 'B', 'C'};

// Converte letra da cor (A/B/C) para o pino do LED correspondente.
int ledPinFromLetter(char letter) {
  if (letter == 'A') return LED_A;
  if (letter == 'B') return LED_B;
  return LED_C;
}

// Atalhos para controlar todos os LEDs de uma vez.
void allLedsOff() {
  digitalWrite(LED_A, LOW);
  digitalWrite(LED_B, LOW);
  digitalWrite(LED_C, LOW);
}

void allLedsOn() {
  digitalWrite(LED_A, HIGH);
  digitalWrite(LED_B, HIGH);
  digitalWrite(LED_C, HIGH);
}

// Exibe a sequência recebida e, depois, libera o jogador para responder.
void showSequenceAndGo() {
  // Durante exibição da sequência não aceitamos entrada do jogador.
  acceptingInput = false;

  // Sinal visual pré-rodada: todos acesos por 3s, apagados por 1s.
  allLedsOn();
  delay(3000);
  allLedsOff();
  delay(1000);

  // Exibição da sequência, cor por cor.
  for (int i = 0; i < sequenceLength; i++) {
    int ledPin = ledPinFromLetter(sequenceBuffer[i]);
    digitalWrite(ledPin, HIGH);
    delay(450);
    allLedsOff();
    delay(250);
  }

  // "GO": termina exibição e inicia janela de entrada.
  allLedsOff();
  roundStartMs = millis();
  acceptingInput = true;
}

// Publica uma ação de botão no tópico game/action em JSON.
void publishAction(char pressedLetter, float elapsedSec) {
  StaticJsonDocument<192> doc;
  doc["clientId"] = CLIENT_ID;
  doc["rodada"] = currentRound;
  doc["botaoApertado"] = String(pressedLetter);
  doc["tempoDecorrido"] = elapsedSec;

  char payload[192];
  serializeJson(doc, payload);
  mqttClient.publish(TOPIC_ACTION, payload);
}

// Processa a mensagem de sequência enviada pelo servidor.
void handleSequenceMessage(const JsonDocument &doc) {
  // Lê metadata da rodada.
  currentRound = doc["rodada"] | 0;
  currentRoundTimeLimitSec = currentRound + 2;
  // Em leitura const de JsonDocument, usamos JsonArrayConst.
  JsonArrayConst sequence = doc["sequencia"].as<JsonArrayConst>();
  sequenceLength = 0;

  // Copia a sequência JSON para um buffer simples de chars.
  for (JsonVariantConst value : sequence) {
    if (sequenceLength >= 63) break;
    const char *token = value.as<const char *>();
    if (!token || token[0] == '\0') continue;
    sequenceBuffer[sequenceLength++] = token[0];
  }
  sequenceBuffer[sequenceLength] = '\0';

  showSequenceAndGo();
}

// Callback central do MQTT: decide o que fazer com cada tópico recebido.
void mqttCallback(char *topic, byte *payload, unsigned int length) {
  if (strcmp(topic, TOPIC_SEQUENCE) == 0) {
    StaticJsonDocument<768> doc;
    DeserializationError error = deserializeJson(doc, payload, length);
    if (error) return;
    handleSequenceMessage(doc);
    return;
  }
}

// Conecta ao Wi-Fi e bloqueia até conectar.
void connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
  }
}

// Conecta ao broker MQTT e assina os tópicos necessários.
void connectMQTT() {
  while (!mqttClient.connected()) {
    if (mqttClient.connect(CLIENT_ID)) {
      mqttClient.subscribe(TOPIC_SEQUENCE);
      allLedsOn();
    } else {
      delay(1000);
    }
  }
}

// Lê botões, calcula tempo decorrido e publica ações do jogador.
void processButtons() {
  // Se não está na janela de jogada, ignora botões.
  if (!acceptingInput) return;

  // Tempo desde o "GO" da rodada.
  float elapsedSec = (millis() - roundStartMs) / 1000.0f;
  // Se estourou o tempo, encerra entrada localmente.
  if (elapsedSec > (float)currentRoundTimeLimitSec) {
    acceptingInput = false;
    allLedsOn();
    return;
  }

  for (int i = 0; i < 3; i++) {
    bool currentState = digitalRead(buttonPins[i]);
    // Detecta apenas a transição HIGH -> LOW (botão pressionado).
    bool fallingEdge = (lastButtonState[i] == HIGH && currentState == LOW);
    lastButtonState[i] = currentState;

    if (!fallingEdge) continue;

    int ledPin = ledPins[i];
    // Feedback visual curto do botão pressionado.
    digitalWrite(ledPin, HIGH);
    // Envia tempo com 1 casa decimal (ex.: 1.3s).
    publishAction(letters[i], ((int)(elapsedSec * 10)) / 10.0f);
    delay(80);
    allLedsOff();
  }
}

// setup() roda uma vez ao ligar/reiniciar a placa.
void setup() {
  // Botões com pull-up interno (pressionado = LOW).
  pinMode(BTN_A, INPUT_PULLUP);
  pinMode(BTN_B, INPUT_PULLUP);
  pinMode(BTN_C, INPUT_PULLUP);

  // Inicialização dos LEDs.
  pinMode(LED_A, OUTPUT);
  pinMode(LED_B, OUTPUT);
  pinMode(LED_C, OUTPUT);
  allLedsOn();

  // Inicialização de rede e cliente MQTT.
  connectWiFi();
  mqttClient.setServer(MQTT_HOST, MQTT_PORT);
  mqttClient.setCallback(mqttCallback);
}

// loop() roda continuamente.
void loop() {
  // Reconecta Wi-Fi/MQTT se cair.
  if (WiFi.status() != WL_CONNECTED) {
    connectWiFi();
  }

  if (!mqttClient.connected()) {
    connectMQTT();
  }

  // Mantém cliente MQTT processando mensagens e pings.
  mqttClient.loop();
  // Lógica local de botões/jogada.
  processButtons();
}
