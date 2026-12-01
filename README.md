# Mackestacionamento

## Visão geral

O Mackestacionamento é um protótipo de IoT para **estacionamentos fechados**. Ele monitora quatro vagas, registra entradas e saídas de veículos e sinaliza se há espaço disponível. Para reduzir o consumo de energia, a iluminação complementar é acionada por 60 segundos quando há movimentação no setor. A iluminação mínima continua ligada.

[Abra a simulação no Wokwi](https://wokwi.com/projects/482231220830610433)

## Relação com a ODS 7

A **ODS 7** busca ampliar o acesso a serviços de energia acessíveis, confiáveis, sustentáveis e modernos. O projeto se relaciona com a **meta 7.3**, que busca dobrar a taxa global de melhoria da eficiência energética até 2030. [Nações Unidas no Brasil — ODS 7](https://brasil.un.org/pt-br/sdgs/7)

Na simulação, comparamos dois cenários com a mesma iluminação mínima. No convencional, a iluminação complementar fica ligada o tempo todo. No inteligente, ela é ligada por demanda em cada setor. Estimamos o consumo em kWh usando a potência de referência e o tempo em que as luzes ficam ligadas. Nos testes do protótipo, a economia estimada foi de **77,6% a 78,0% em operação** e chegou a **80% em repouso**.

## Arquitetura e fluxo de dados

Um único ESP32 lê os botões que simulam as vagas e a catraca e controla os LEDs dos dois setores e da sinalização de acesso. O **Node-RED** recebe os eventos por MQTT e envia os comandos de iluminação e sinalização. Os dados ficam no **InfluxDB** e são exibidos no **Grafana**.

```mermaid
flowchart TD
    ESP["ESP32 no Wokwi"] <-->|"Eventos e comandos"| MQTT["Broker MQTT"]
    MQTT <--> NR["Node-RED"]
    API["Open-Meteo"] -->|Dados solares| NR
    NR -->|Séries temporais| DB["InfluxDB"]
    DB -->|Consultas SQL| GF["Grafana"]
```

## Montagem do circuito no Wokwi

A simulação usa um ESP32 DevKitC V4, seis botões e quatro LEDs. Os LEDs brancos ficam acima dos botões das vagas do setor correspondente. Na catraca, o LED verde indica disponibilidade e o vermelho indica lotação.

| Área | Entradas | Saídas |
| :--- | :--- | :--- |
| Setor A (direita) | V1 no GPIO 25 e V2 no GPIO 26 | LED branco no GPIO 18 |
| Setor B (esquerda) | V3 no GPIO 27 e V4 no GPIO 14 | LED branco no GPIO 19 |
| Catraca | Entrada no GPIO 32 e saída no GPIO 33 | LED verde no GPIO 21 e vermelho no GPIO 22 |

Os botões usam `INPUT_PULLUP` e compartilham o GND. Cada LED tem um resistor de 220 Ω em série. Após 10 segundos de indisponibilidade do MQTT, o firmware acende a iluminação complementar dos dois setores como estado seguro.

## Regras de funcionamento

| Evento | Comportamento |
| --- | --- |
| Pressionar um botão de vaga | O firmware alterna o estado da vaga entre livre e ocupada e publica o evento com o setor correspondente. |
| Pressionar entrada ou saída | O ESP32 publica um evento da catraca e o Node-RED atualiza a contagem correspondente. |
| Movimento em um setor | O Node-RED aciona a iluminação complementar do setor por 60 segundos. |
| Atualização da disponibilidade | O Node-RED envia o estado de acesso ao ESP32, que acende o LED verde ou vermelho. |

## Comunicação MQTT

O ESP32 se conecta à rede simulada `Wokwi-GUEST` e usa a biblioteca `PubSubClient` para trocar mensagens com o broker. Os tópicos usam o prefixo `Mackestacionamento/`.

| Tópico | Direção | Conteúdo |
| --- | --- | --- |
| `sensor/catraca` | ESP32 → Node-RED | Evento de entrada ou saída |
| `sensor/vagas` | ESP32 → Node-RED | Vaga, setor e estado de ocupação |
| `atuador/setorA` e `atuador/setorB` | Node-RED → ESP32 | Comando de iluminação complementar do setor |
| `atuador/acesso` | Node-RED → ESP32 | Estado de acesso, como `LIVRE` ou `LOTADO` |

## Dados e dashboard

O Node-RED registra eventos de ocupação, contagens da catraca, tempo de iluminação e consumo estimado no bucket `estacionamento_inteligente` do InfluxDB. O Grafana consulta os dados em SQL para exibir a disponibilidade de vagas e comparar os cenários de consumo.

A **Open-Meteo** fornece os horários de nascer e pôr do sol e o período do dia em São Paulo. Essas informações contextualizam os gráficos. Os comandos de iluminação são gerados a partir dos eventos de movimentação do estacionamento.

## Resultados da simulação

No ciclo monitorado, a diferença estimada de consumo entre os dois cenários foi de **0,206 kWh**. A iluminação complementar ficou ligada por **149 s no setor A** e **85,4 s no setor B**. Os valores foram calculados com base na potência de referência e no tempo de acionamento registrado na simulação.

## Como reproduzir a simulação

1. **Wokwi**
   * Abra o [circuito no Wokwi](https://wokwi.com/projects/482231220830610433). O circuito usa um único ESP32, e a aba `libraries.txt` inclui a biblioteca `PubSubClient`.
   * Inicie a simulação e aguarde a mensagem `[MQTT] Conectado e inscrito nos tópicos dos atuadores.` no monitor serial.
2. **Node-RED**
   * Importe o arquivo `node-red/fluxo.json` na sua instância do Node-RED.
   * Configure as credenciais do seu bucket `estacionamento_inteligente` (URL, Token e Organização) nos 5 nós `influxdb out`.
   * Confira a configuração MQTT do fluxo. A simulação usa `broker.hivemq.com:1883` e o prefixo `Mackestacionamento/`.
   * Clique em **Deploy** e dispare o `inject` da Open-Meteo para a primeira leitura solar.
3. **Grafana**
   * Configure o Data Source do **InfluxDB** utilizando **SQL** como linguagem de consulta.
   * Importe o dashboard em `Grafana/` (as consultas SQL já estão configuradas sem a macro `$__timeFilter` e utilizam a transformação `Partition by values` para segmentação por tags).
   * Ative o *auto-refresh* (ex.: `5s`).
4. **Teste rápido**
   * Pressione V1 ou V2 e confira o evento no monitor serial, a atualização da ocupação no dashboard e o acionamento do LED branco do setor A. Repita com V3 ou V4 para o setor B.
   * Pressione os botões de entrada e saída e confira os eventos da catraca no monitor serial e os contadores no dashboard.

## Arquivos do repositório

| Pasta | Conteúdo |
| --- | --- |
| `ESP32/` | Firmware e circuito do Wokwi |
| `node-red/` | Fluxo de automação e integrações |
| `Grafana/` | Dashboard e consultas SQL |
| `Docs/` | Artigo e imagens |

## Autores

Desenvolvido como projeto acadêmico no curso de **Sistemas de Informação — Universidade Presbiteriana Mackenzie**.

* **Eduardo Carmo** ([@Carmoso](https://github.com/Carmoso))
* **Ana Clara Soares** ([@Aclssilva](https://github.com/Aclssilva))
* **Isadora Piloto** ([@Dora136](https://github.com/Dora136))
