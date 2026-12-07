# 🚗 Mackestacionamento — Estacionamento Inteligente com Eficiência Energética (ODS 7)

Protótipo IoT de monitoramento de vagas, controle de acesso por cancelas e iluminação complementar sob demanda, desenvolvido com foco na **Meta 7.3 do ODS 7 (Eficiência Energética)** da ONU.

O sistema simula um andar de estacionamento dividido em dois setores (**Setor A** e **Setor B**), acionando a iluminação complementar apenas quando há movimentação nas vagas, combinando contexto climático externo (**Open-Meteo**) e comparando em tempo real o consumo energético e financeiro frente a um estacionamento convencional.

🎥 **Vídeo de demonstração:** [Assista no YouTube](https://www.youtube.com/watch?v=OR7L6JaxHII)

👥 **Integrantes:** Ana Clara Soares([@Aclssilva](https://github.com/Aclssilva)), Eduardo Cardoso do Carmo([@Carmoso](https://github.com/Carmoso)) e Isadora Piloto([@Dora136](https://github.com/Dora136))

---

## 🌍 Proposta ODS 7 e Apoio ao Gerenciamento

A proposta do **Mackestacionamento** ataca diretamente o desperdício de energia em estacionamentos convencionais, onde todas as luminárias permanecem acesas ininterruptamente independentemente da circulação de veículos. Alinhado à **Meta 7.3 do ODS 7** (dobrar a taxa global de melhoria da eficiência energética), o sistema opera em duas camadas:

1. **Iluminação complementar sob demanda (Redução de OPEX):** mantém uma iluminação mínima de segurança constante (**20 W por setor**, totalizando **40 W**) e aciona a iluminação complementar (**80 W por setor**) via relés apenas quando há movimentação real nas vagas daquela zona, por **60 segundos** via Node-RED. Em repouso, a carga cai de **200 W** para **40 W**, alcançando até **80% de economia energética**.
2. **Sensor Virtual de Luminosidade via API Open-Meteo (Redução de CAPEX):** em vez de instalar e manter sensores físicos de luz (LDR/luxímetros) em áreas externas ou semiabertas, cruza o ciclo solar (`is_day`) com a cobertura de nuvens (`cloud_cover`). Quando há luz natural suficiente (`is_day == 1` e `cloud_cover < 70%`), o acionamento artificial é inibido; à noite ou em dias nublados/chuvosos (`cloud_cover` $\ge 70\%$), a iluminação é liberada para preservar a segurança.

### Como a Solução Auxilia o Gerente do Estacionamento

Mais do que automatizar lâmpadas, a arquitetura transforma telemetria operacional em indicadores acionáveis no Grafana:

| Recurso / Indicador no Painel | Como Auxilia o Gerente | Impacto na Gestão e ODS 7 |
|---|---|---|
| **Semáforo de Economia (%)** | Limiares visuais (*thresholds*) destacam em verde operações acima de **70%** de economia. | Permite auditar em segundos se o estacionamento está cumprindo a meta de eficiência energética. |
| **Economia em kWh e R$ (Tarifa B3)** | Converte a redução técnica de consumo em valor monetário real (tarifa comercial Grupo B — Subgrupo B3, referência ANEEL). | Traduz sustentabilidade em **retorno financeiro (payback)**, facilitando a justificativa de investimentos para a diretoria. |
| **Consumo Inteligente vs. Convencional** | Contrasta a curva real sob demanda com a linha de base de 200 W contínuos. | Evidencia o desperdício evitado ao longo do tempo para relatórios gerenciais e auditorias ESG. |
| **Tempo de Iluminação (Setor A vs. Setor B)** | Gráfico de barras horizontais (*Bar Gauge*) compara o tempo de acionamento entre zonas. | Identifica setores ociosos ou sobrecarregados, permitindo recalibrar o temporizador de 60 s ou redistribuir vagas rotativas/preferenciais. |
| **Ocupação + Controle de Acesso** | Cruza o estado das vagas (`V1`–`V4`) com o fluxo de cancelas e sinalização automática (verde/vermelho). | Garante que a economia de energia não comprometa o fluxo de entrada/saída nem a segurança dos usuários. |
| **Sensor Virtual (Open-Meteo)** | Monitora condições climáticas e período solar em tempo real no dashboard. | Apoia políticas de desligamento diurno em pavimentos abertos sem exigir compra ou manutenção de sensores físicos. |

> **Governança e Segurança Operacional (*Fail-safe*):** em caso de perda de comunicação MQTT por mais de **10 segundos**, o ESP32 das vagas aciona automaticamente a iluminação dos dois setores para evitar áreas escuras; paralelamente, após **7 segundos** sem atualização de ocupação, o ESP32 das cancelas bloqueia a entrada e ativa a sinalização vermelha, evitando superlotação.

---

## 🏗️ Arquitetura do Sistema

A solução utiliza **dois dispositivos ESP32** simulados no Wokwi, divididos por **área funcional** (cada placa reúne sensores e atuadores da mesma zona) e integrados via **MQTT**:

```text
┌─────────────────────────────┐         MQTT (HiveMQ)         ┌──────────────────────────────┐
│  ESP32 1: esp32_vagas_01    │  andar/ocupadas (Retain) ───► │  ESP32 2: esp32_cancelas_01  │
│  • 4 Chaves (V1..V4)        │                               │  • 2 Botões (Entrada/Saída)  │
│  • 2 Relés + LEDs (Setor A/B)│                               │  • 2 Servomotores (Cancelas) │
└──────────────┬──────────────┘                               │  • 1 Relé (Verde / Vermelho) │
               │ sensor/vagas                                 └──────────────┬───────────────┘
               │ ▲ atuador/setorA & setorB                                   │ sensor/catraca
               ▼ │                                                           ▼
       ┌────────────────────────────────────────────────────────────────────────────┐
       │                          Node-RED (Orquestração)                           │
       │  • Temporizador de 60s por setor   • Cálculo energético e financeiro (B3)  │
       │  • API Open-Meteo como Sensor Virtual de Luminosidade (is_day + nuvens)    │
       └─────────────────────────────────────┬──────────────────────────────────────┘
                                             ▼
                               ┌───────────────────────────┐
                               │  InfluxDB Cloud Serverless│
                               └─────────────┬─────────────┘
                                             ▼
                               ┌───────────────────────────┐
                               │    Grafana (Dashboard)    │
                               └───────────────────────────┘
```

### Componentes de Hardware (Wokwi)

| Dispositivo | Entradas (Sensores) | Saídas (Atuadores) |
|---|---|---|
| **ESP32 Vagas** (`esp32_vagas_01`) | Chaves deslizantes `V1` (GPIO 25), `V2` (GPIO 26) — Setor A;<br>`V3` (GPIO 27), `V4` (GPIO 14) — Setor B | Relé A (GPIO 18) → LED branco Setor A ($220\ \Omega$);<br>Relé B (GPIO 19) → LED branco Setor B ($220\ \Omega$) |
| **ESP32 Cancelas** (`esp32_cancelas_01`) | Botão Entrada (GPIO 32);<br>Botão Saída (GPIO 33) | Servo Entrada (GPIO 25); Servo Saída (GPIO 26);<br>Relé Sinalização (GPIO 21) → LED Verde `NO` / LED Vermelho `NC` ($220\ \Omega$) |

---

## 📁 Estrutura do Repositório

```text
mackestacionamento/
├── wokwi/
│   ├── vagas/
│   │   ├── sketch.ino          # Firmware do esp32_vagas_01
│   │   ├── diagram.json        # Circuito de vagas e relés (transistor: pnp)
│   │   └── libraries.txt       # PubSubClient
│   └── cancelas/
│       ├── sketch.ino          # Firmware do esp32_cancelas_01
│       ├── diagram.json        # Circuito de cancelas, servos e sinalização (transistor: pnp)
│       └── libraries.txt       # PubSubClient, ESP32Servo
├── nodered/
│   └── flows.json              # Fluxo completo (MQTT, timer 60s, cálculo B3, Open-Meteo, InfluxDB)
├── grafana/
│   └── dashboard.json          # Exportação do dashboard operacional e ODS 7
└── README.md
```

---

## ✅ Pré-requisitos

1. Navegador web com acesso ao **[Wokwi](https://wokwi.com/)** (gratuito).
2. **[Node-RED](https://nodered.org/)** instalado localmente (`Node.js 18+`) ou hospedado em nuvem.
3. Conta gratuita no **[InfluxDB Cloud Serverless](https://www.influxdata.com/)**.
4. Conta gratuita no **[Grafana Cloud](https://grafana.com/)** (ou Grafana local).

> **Broker MQTT:** o projeto utiliza o broker público `broker.hivemq.com` (porta `1883`, sem autenticação). Para isolar seus testes, basta alterar o prefixo `Mackestacionamento/` nos dois arquivos `sketch.ino` e no fluxo do Node-RED.

---

## 🚀 Passo a Passo para Rodar o Projeto

### 1. Configurar o InfluxDB

1. Crie uma conta no **InfluxDB Cloud Serverless** e crie um **Bucket** (ex.: `mackestacionamento`).
2. Em **API Tokens**, gere um token com permissão de leitura e escrita para esse bucket.
3. Anote: **URL do servidor**, **Organization**, **Bucket** e **API Token**.

As medições (*measurements*) gravadas pelo Node-RED serão: `eventos_vagas`, `fluxo_catraca`, `iluminacao`, `energia_estimada` e `contexto_api`.

---

### 2. Configurar e Rodar o Node-RED

1. Caso rode localmente, instale e inicie o Node-RED:
   ```bash
   npm install -g --unsafe-perm node-red
   node-red
   ```
   Acesse `http://localhost:1880`.
2. Em **☰ → Manage palette → Install**, instale o pacote `node-red-contrib-influxdb`.
3. Importe `nodered/flows.json` em **☰ → Import**.
4. Abra os nós **`influxdb out`**, selecione a versão **2.0** (ou compatível com seu bucket) e insira sua **URL**, **Organization**, **Bucket** e **API Token**.
5. Confira se os nós **`mqtt out`** de `Mackestacionamento/atuador/setorA` e `Mackestacionamento/atuador/setorB` estão com **`Retain: true`**.
6. Clique em **Deploy**.

---

### 3. Executar as Simulações no Wokwi

Os dois dispositivos **precisam rodar simultaneamente** (em duas abas do navegador):

1. **Aba 1 — Vagas (`esp32_vagas_01`):**
   * Carregue `wokwi/vagas/sketch.ino` e `diagram.json` no Wokwi.
   * Em **Library Manager**, adicione `PubSubClient`.
   * Clique em **Start Simulation** e aguarde `[MQTT] Conectado.` no Serial Monitor.
2. **Aba 2 — Cancelas (`esp32_cancelas_01`):**
   * Carregue `wokwi/cancelas/sketch.ino` e `diagram.json` no Wokwi.
   * Em **Library Manager**, adicione `PubSubClient` e `ESP32Servo`.
   * Clique em **Start Simulation** e aguarde `[MQTT] Conectado.` e `[STATUS] Ocupadas: 0`.

> ⚠️ **Relés no Wokwi:** os firmwares acionam os módulos relé em nível lógico baixo (**`LOW`**). Nos arquivos `diagram.json`, mantenha `"transistor": "pnp"` nos três módulos `wokwi-relay-module`.

---

### 4. Configurar o Dashboard no Grafana

1. Em **Connections → Data sources → Add data source → InfluxDB**, selecione **Query Language: SQL** e configure **URL**, **Database/Bucket** e **Token**.
2. Importe `grafana/dashboard.json` em **Dashboards → New → Import** e vincule ao data source criado.
3. As consultas SQL utilizam filtragem explícita (`IS NOT NULL`) para garantir integridade das séries em tempo real.

---

## 📡 Tópicos MQTT e Payloads

| Tópico | Publicador | Assinante(s) | Retain | Exemplo de Payload |
|---|---|---|---|---|
| `Mackestacionamento/sensor/vagas` | `esp32_vagas_01` | Node-RED | Não | `{"dispositivo":"esp32_vagas_01","tipo_evento":"mudanca_vaga","vaga":"V1","setor":"A","estado":1,"sequencia":1}` |
| `Mackestacionamento/andar/ocupadas` | `esp32_vagas_01` | `esp32_cancelas_01` | **Sim** | `0` a `4` (a cada mudança ou a cada 2 s) |
| `Mackestacionamento/sensor/catraca` | `esp32_cancelas_01` | Node-RED | Não | `{"dispositivo":"esp32_cancelas_01","tipo_evento":"entrada","vaga":null,"estado":1,"sequencia":1}` |
| `Mackestacionamento/atuador/setorA` | Node-RED | `esp32_vagas_01` | **Sim** | `1` / `0` |
| `Mackestacionamento/atuador/setorB` | Node-RED | `esp32_vagas_01` | **Sim** | `1` / `0` |
| `Mackestacionamento/atuador/acesso` | Node-RED | `esp32_cancelas_01` | Não | `{"acao":"liberar_acesso","evento":"entrada","estado":1}` |

---

## ⚡ Metodologia de Cálculo Energético, Financeiro e Sensor Virtual (ODS 7)

### 1. Cálculo de Energia e Valoração Financeira (Tarifa B3)
O Node-RED integra o consumo acumulado a cada mudança de estado dos setores ou a cada pulso periódico de 15 segundos:

* **Cenário Convencional ($P_{\text{conv}}$):** **200 W** constantes (iluminação ininterrupta).
* **Cenário Inteligente ($P_{\text{int}}$):** **40 W** fixos (20 W mínimos de segurança por setor) + **80 W** por setor ativo:
  * Repouso (0 setores): **40 W** → **80% de economia**
  * 1 setor ativo: **120 W**
  * 2 setores ativos: **200 W**

$$\Delta E_{\text{kWh}} = \frac{P_{\text{watts}} \times \Delta t_{\text{segundos}}}{3.600.000} \qquad \text{Economia (\%)} = \left(\frac{E_{\text{conv}} - E_{\text{int}}}{E_{\text{conv}}}\right) \times 100$$

* **Economia Financeira ($\text{R\$}$):** calculada diretamente sobre a energia economizada ($\text{kWh}$) aplicando a tarifa convencional do **Grupo B (Subgrupo B3 — Comercial/Serviços, referência ANEEL)**.
* **Semáforo de Conformidade (Meta 7.3):** no Grafana, o indicador `Economia (%)` usa *thresholds* visuais destacando em verde operações acima da meta de **70%** (atingindo **80%** nos ensaios).
* **Carga por Setor:** o tempo de iluminação dos Setores A e B é exibido em **Bar Gauge** horizontal para facilitar a identificação de assimetrias e recalibração do temporizador de 60 s.

### 2. Sensor Virtual de Luminosidade (API Open-Meteo)
O Node-RED consulta a API **Open-Meteo** combinando ciclo solar (`is_day`) e cobertura de nuvens (`cloud_cover`, em %), dispensando sensores físicos de luminosidade (LDR/luxímetros) e reduzindo CAPEX:

* **Luz natural suficiente** (`is_day == 1` e `cloud_cover < 70%`) → `permitir_iluminacao = 0` (inibe luminárias externas/perimetrais).
* **Baixa luminosidade natural** (`is_day == 0` ou `cloud_cover >= 70%`) → `permitir_iluminacao = 1` (libera iluminação em períodos noturnos, nublados ou chuvosos).

---

## 🧪 Checklist de Testes e Regras de Negócio

1. **Vaga livre (RN-02 / RN-03 / RN-04):** Com menos de 4 chaves ocupadas, o LED **verde (`DISPONÍVEL`)** acende nas Cancelas e o botão **ENTRADA** gira o servo a 90° por 3 segundos.
2. **Estacionamento lotado (RN-03 / RN-04):** Acione `V1`, `V2`, `V3` e `V4` no ESP32 de Vagas. O LED nas Cancelas muda para **vermelho (`LOTADO`)** e o botão **ENTRADA** fica bloqueado.
3. **Saída com andar lotado (RN-03):** Mesmo com o LED vermelho aceso, o botão **SAÍDA** continua liberando o servo de saída normalmente.
4. **Iluminação por setor (RN-05 / RN-06):** Alterar `V1` ou `V2` liga o LED branco do **Setor A** por 60 s; alterar `V3` ou `V4` liga o LED branco do **Setor B** por 60 s.
5. **Fail-safe de comunicação (RN-10):**
   * Sem MQTT por **10 s**, o ESP32 de Vagas liga automaticamente os dois relés de iluminação.
   * Sem atualização de `andar/ocupadas` por **7 s**, o ESP32 de Cancelas acende o LED vermelho e bloqueia a entrada.

---

## 🛠️ Solução de Problemas Comuns

* **Botão de entrada não mexe o servo:** Verifique se o ESP32 de **Vagas** está rodando ao mesmo tempo e conectado ao MQTT, com pelo menos uma vaga livre.
* **LEDs funcionam invertidos:** Confira se todos os módulos relé nos arquivos `diagram.json` estão com `"transistor": "pnp"`.
* **Simulação lenta no Wokwi:** Garanta que `mqtt.setKeepAlive(60)` esteja configurado e que o tópico `andar/ocupadas` publique com `retain = true`.
* **Dashboard sem dados:** Confira no **Debug** do Node-RED se há erro HTTP 401 no InfluxDB e ajuste o intervalo de tempo no Grafana (ex.: `Last 30 minutes`).
