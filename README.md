# ESP8266 - Genius Multiplayer

Firmware da placa ESP8266 (Wemos D1 R2) para participar do jogo via MQTT.

## Arquivo principal

- `main.ino`

## Mapeamento de pinos (Wemos D1 R2)

- Cor A: `btnA = D1` | `ledA = D6`
- Cor B: `btnB = D2` | `ledB = D7`
- Cor C: `btnC = D5` | `ledC = D3` (pino de boot, usado apenas para LED)

## Esquema de ligação sugerido

- Botões:
  - Um terminal do botão no pino (`D1`, `D2`, `D5`).
  - Outro terminal em `GND`.
  - Firmware usa `INPUT_PULLUP`.
- LEDs:
  - `D6`, `D7`, `D3` -> resistor (220R a 330R) -> anodo do LED.
  - Catodo do LED -> `GND`.

## Bibliotecas necessárias

- `PubSubClient`
- `ArduinoJson`
- Core ESP8266 para Arduino IDE/PlatformIO.

## Configuração

Edite no `main.ino`:

- `WIFI_SSID`
- `WIFI_PASSWORD`
- `MQTT_HOST`
- `CLIENT_ID`

## Comportamento implementado

- Assina `game/sequence` e reproduz sequência nos LEDs.
- Antes da sequência:
  - todos acesos por 3s;
  - todos apagados por 1s;
  - inicia a reprodução da sequência.
- Fora da janela de jogo, os LEDs ficam todos acesos.
- Durante a reprodução da sequência e durante a entrada do jogador, os LEDs não ficam todos acesos.
- Durante a rodada, publica em `game/action`:
  - `clientId`, `rodada`, `botaoApertado`, `tempoDecorrido`.
