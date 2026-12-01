# 🚗 Mackestacionamento — Sistema de Estacionamento Inteligente (IoT)

Protótipo funcional de um **estacionamento inteligente baseado em IoT** com foco em monitoramento de ocupação em tempo real, controle de acesso automatizado e **eficiência energética** por meio de iluminação complementar sob demanda.

O projeto integra hardware simulado (ESP32 no Wokwi), mensageria MQTT, orquestração em Node-RED, persistência em banco de dados de séries temporais (InfluxDB Cloud Serverless com SQL), enriquecimento de contexto via API externa (Open-Meteo) e visualização em tempo real no Grafana Cloud.

---

## 🎯 Principais Funcionalidades

* **Monitoramento de Vagas em Tempo Real:** Detecção individual de ocupação para 4 vagas (`V1` a `V4`) com atualização instantânea de disponibilidade.
* **Controle de Fluxo (Catraca):** Contabilização acumulada de entradas e saídas de veículos.
* **Semáforo de Acesso Automatizado:** Acionamento de LEDs físico-simulados (`LIVRE` em verde / `LOTADO` em vermelho) com garantia de sincronismo via flag `Retain` no protocolo MQTT.
* **Iluminação Inteligente por Setor:** Acionamento sob demanda da iluminação complementar (`Setor A` e `Setor B`) com temporizador de **60 segundos** após movimentação, reduzindo o desperdício energético.
* **Cálculo Contínuo de Eficiência Energética:** Comparação em tempo real entre o cenário convencional (iluminação constante) e o cenário inteligente, atualizado a cada **15 segundos**.
* **Contexto Solar (API Externa):** Consulta periódica à API **Open-Meteo** (coordenadas de São Paulo) em fluxo isolado para registro de nascer do sol, pôr do sol e período (`dia`/`noite`), sem interferir na malha local de atuação.

---

## 🏗️ Arquitetura e Stack Tecnológica

![Arquitetura do Mackestacionamento: dois nós de setor idênticos, broker MQTT, Node-RED, Open-Meteo, InfluxDB e Grafana](Docs/img/arquitetura.png)

| Camada | Tecnologia / Serviço | Papel no Projeto |
| :--- | :--- | :--- |
| **Hardware (Simulado)** | 2x ESP32 idênticos (Wokwi) | Um **nó por setor**, com sensores e atuadores no mesmo dispositivo: botões de entrada, saída e das 2 vagas do setor; LEDs da iluminação do setor e do semáforo de acesso. |
| **Conectividade** | Wi-Fi integrado do ESP32 | Rede virtual `Wokwi-GUEST` (aberta, canal 6), que dá saída para a internet. |
| **Mensageria** | MQTT (HiveMQ Public Cloud) | Transporte leve de telemetria e comandos (`broker.hivemq.com:1883`). |
| **Orquestração** | Node-RED | Regras de negócio, `trigger` de 60s, cálculo de kWh (`tick` de 15s) e consumo da API Open-Meteo. |
| **API Externa** | Open-Meteo | Contexto solar de São Paulo (`sunrise`, `sunset`, `is_day`). |
| **Banco de Dados** | InfluxDB Cloud Serverless (AWS) | Persistência de séries temporais no bucket `estacionamento_inteligente` com consultas em **SQL**. |
| **Visualização** | Grafana Cloud | Dashboard unificado com 7 painéis divididos em 2 seções (*Vagas* e *Eficiência Energética e Contexto*). |

---

## 🔌 Dispositivo: nó de setor

Os dois ESP32 usam **o mesmo circuito e o mesmo firmware** ([`ESP32/No-Setor-Wokwi.ino`](ESP32/No-Setor-Wokwi.ino)). Cada nó fica em um setor do estacionamento e reúne os sensores e os atuadores daquele setor; uma chave no GPIO4, lida na inicialização, define qual setor o nó atende.

![Ligações do nó de setor: quatro botões e uma chave seletora como entradas, três LEDs como saídas](Docs/img/ligacoes-no-setor.png)

| Chave (GPIO4) | Setor | Vagas | Assina | Identificador |
| :--- | :--- | :--- | :--- | :--- |
| Aberta (HIGH) | A | `V1`, `V2` | `atuador/setorA`, `atuador/acesso` | `esp32_setor_A` |
| Em GND (LOW) | B | `V3`, `V4` | `atuador/setorB`, `atuador/acesso` | `esp32_setor_B` |

Por que um nó por setor, e não um dispositivo só de sensores e outro só de atuadores:

* **Sensores e atuadores do mesmo setor ficam fisicamente juntos**, então compartilham um microcontrolador em vez de exigir dois.
* **Expansão por replicação:** um setor novo é mais um nó igual, com outra posição da chave (ou outro perfil no firmware), sem redesenhar o circuito.
* **Falha isolada:** se um nó cai, o outro setor continua monitorando e atuando. Sem broker por mais de 10 s, o nó acende a iluminação do próprio setor (estado seguro).

### Conexão Wi-Fi

O ESP32 já tem rádio Wi-Fi 802.11 b/g/n integrado, portanto **não há módulo de rede externo** (como seria um ESP-01 ligado a um Arduino). No Wokwi, o firmware se associa em modo estação ao ponto de acesso virtual `Wokwi-GUEST` (aberto, canal 6), recebe um IP por DHCP e sai para a internet pelo gateway do simulador. Sobre essa conexão TCP/IP, a biblioteca `PubSubClient` abre a sessão MQTT com o broker. Em um ESP32 físico, a única mudança seria trocar o SSID e a senha pelos da rede local.

### Tópicos MQTT

Prefixo: `Mackestacionamento/`

| Tópico | Sentido | Payload |
| :--- | :--- | :--- |
| `sensor/catraca` | nó → Node-RED | `{"dispositivo":"esp32_setor_A","tipo_evento":"entrada","vaga":null,"estado":1,"sequencia":12}` |
| `sensor/vagas` | nó → Node-RED | `{"dispositivo":"esp32_setor_B","tipo_evento":"mudanca_vaga","vaga":"V3","setor":"B","estado":1,"sequencia":7}` |
| `atuador/setorA`, `atuador/setorB` | Node-RED → nó | `1` / `0` (iluminação complementar do setor) |
| `atuador/acesso` | Node-RED → nós | `LIVRE` / `LOTADO` (com `Retain`) |

A `sequencia` é contada **por dispositivo**: um evento é identificado pelo par `dispositivo` + `sequencia`.

---

## 🌤️ API Externa (Open-Meteo)

A [Open-Meteo](https://open-meteo.com/en/docs) é uma API REST pública de dados meteorológicos, sem chave de acesso. O Node-RED a consulta por `HTTP GET` e recebe JSON com o nascer e o pôr do sol do dia e o indicador dia/noite para as coordenadas de São Paulo:

```text
GET https://api.open-meteo.com/v1/forecast?latitude=-23.55&longitude=-46.63&daily=sunrise,sunset&current=is_day&timezone=America/Sao_Paulo
```

Campos usados da resposta:

| Campo | Significado | Vira no InfluxDB (`contexto_api`) |
| :--- | :--- | :--- |
| `daily.sunrise[0]` | Horário do nascer do sol | `nascer_sol` |
| `daily.sunset[0]` | Horário do pôr do sol | `por_sol` |
| `current.is_day` | `1` de dia, `0` à noite | `classe_dia_noite` (`dia` / `noite`) |

Esse contexto aparece no dashboard ao lado dos dados de energia, para o gestor relacionar consumo e período do dia. A consulta roda em um **fluxo isolado**: se a API ficar fora do ar, o monitoramento das vagas e o acionamento da iluminação continuam funcionando. A API **não** substitui um sensor de luminosidade interno e não desliga a iluminação mínima de segurança.

---

## 🗄️ Modelo de Dados (InfluxDB)

Os dados são persistidos no bucket `estacionamento_inteligente` em 5 medições (*measurements*):

1. **`eventos_vagas`:** Estado individual por vaga (`vaga`, `ocupada`) e totais (`vagas_disponiveis`, `vagas_ocupadas`).
2. **`fluxo_catraca`:** Contadores acumulados (`entradas_acum`, `saidas_acum`).
3. **`iluminacao`:** Tempo acumulado de iluminação complementar ligada por setor (`setor`, `tempo_ligado_s`).
4. **`energia_estimada`:** Consumo acumulado por cenário (`cenario`: `convencional` / `inteligente`), `energia_kwh_acumulada`, `economia_kwh` e `economia_pct`.
5. **`contexto_api`:** Dados solares da Open-Meteo (`fonte`, `nascer_sol`, `por_sol`, `classe_dia_noite`).

---

## 📊 Resultados Obtidos nos Testes

Durante a validação ponta a ponta da prova de conceito, o sistema apresentou os seguintes indicadores:

* **Economia de energia em repouso:** **80,0%**
* **Economia de energia sob operação (com acionamentos reais):** **77,6% a 78,0%**
* **Energia economizada no ciclo monitorado:** **0,206 kWh**
* **Tempo de iluminação complementar registrado:** **149 s** (Setor A) e **85,4 s** (Setor B)
* **Confiabilidade de atuação:** Entrega garantida do comando `"LOTADO"`/`"LIVRE"` no tópico `Mackestacionamento/atuador/acesso` com uso da flag `Retain`.

---

## 📂 Estrutura do Repositório

```text
├── ESP32/
│   ├── No-Setor-Wokwi.ino   # Firmware único do nó de setor (sensores + atuadores)
│   ├── diagram.json         # Circuito do Wokwi (igual nos dois nós)
│   └── libraries.txt        # Biblioteca usada no Wokwi (PubSubClient)
├── node-red/                # Fluxo exportado com regras e integração InfluxDB/Open-Meteo
├── Grafana/                 # JSON do dashboard unificado e queries SQL
├── Docs/                    # Artigo acadêmico e imagens (Docs/img)
└── README.md
```

---

## 🚀 Como Reproduzir o Projeto

1. **Simulação (Wokwi):**
   * Crie **dois** projetos ESP32 no [Wokwi](https://wokwi.com/). Em cada um, cole o conteúdo de `ESP32/No-Setor-Wokwi.ino` no `sketch.ino`, o de `ESP32/diagram.json` no `diagram.json` e adicione a biblioteca `PubSubClient`.
   * Em um dos projetos, mude a chave seletora para a posição que liga o GPIO4 ao GND: esse passa a ser o nó do **Setor B**. O outro fica como **Setor A**.
   * Inicie as duas simulações. O monitor serial mostra o setor assumido (`=== No do Setor A ...` / `=== No do Setor B ...`).
2. **Orquestração (Node-RED):**
   * Importe o arquivo `node-red/fluxo.json` na sua instância do Node-RED.
   * Configure as credenciais do seu bucket `estacionamento_inteligente` (URL, Token e Organização) nos 5 nós `influxdb out`.
   * Clique em **Deploy** e dispare o `inject` da Open-Meteo para a primeira leitura solar.
3. **Visualização (Grafana):**
   * Configure o Data Source do **InfluxDB** utilizando **SQL** como linguagem de consulta.
   * Importe o dashboard em `Grafana/` (as consultas SQL já estão configuradas sem a macro `$__timeFilter` e utilizam a transformação `Partition by values` para segmentação por tags).
   * Ative o *auto-refresh* (ex.: `5s`) e interaja com os botões no Wokwi para acompanhar as atualizações em tempo real.

---

## 👨‍💻 Autores

Desenvolvido como projeto acadêmico no curso de **Sistemas de Informação — Universidade Presbiteriana Mackenzie**.

* **Eduardo Carmo** ([@Carmoso](https://github.com/Carmoso))
* **Ana Clara Soares** ([@Aclssilva](https://github.com/Aclssilva))
* **Isadora Piloto** ([@Dora136](https://github.com/Dora136))
