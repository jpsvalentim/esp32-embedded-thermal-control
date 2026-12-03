# Controle térmico embarcado com ESP32, NTC e motor de passo

![Plataforma](https://img.shields.io/badge/Plataforma-ESP32-blue) ![Linguagem](https://img.shields.io/badge/Linguagem-C%2B%2B-blue) ![Simulação](https://img.shields.io/badge/Simulação-Wokwi-green)

## Resumo

Este projeto apresenta o desenvolvimento incremental de um sistema embarcado de monitoramento e controle térmico utilizando um ESP32 DevKitC V4, um termistor NTC de 10 kΩ e um motor de passo bipolar acionado por um driver A4988. A aplicação realiza aquisição analógica, conversão das leituras em temperatura por meio da equação Beta, processamento de blocos de 30 amostras e controle ON/OFF de um atuador representativo de um sistema de ventilação. A implementação evoluiu de rotinas bloqueantes para uma arquitetura cooperativa do tipo *superloop*, empregando `millis()` e `micros()` para coordenar atividades com diferentes requisitos temporais. Os experimentos no Wokwi demonstraram a geração de resultados térmicos a cada 3 s, a rotação do motor em teste isolado e a correta alternância dos comandos de ventilação durante a execução integrada. O trabalho constitui um estudo experimental de instrumentação, processamento digital, acionamento e arquitetura de firmware, sem pretensão de validar uma planta térmica física.

**Palavras-chave:** ESP32; sistemas embarcados; ADC; termistor NTC; A4988; controle ON/OFF; escalonamento cooperativo; Wokwi.

## 1. Introdução e objetivos

O projeto foi motivado por uma atividade didática de Sistemas Embarcados & Microcontroladores da UFSCar (aula 3, Prof. Rafael Aroca, março de 2021), originalmente baseada em Arduino Mega, sensor LM35 e relé para ventilação. A adaptação substitui o LM35 por um NTC, a plataforma Arduino Mega pelo ESP32 e o conjunto relé/ventilador por um motor bipolar com driver dedicado. O motor representa a atuação de ventilação, não um ventilador físico.

O objetivo geral é implementar um sistema capaz de adquirir e processar temperaturas periodicamente e comandar um atuador quando a média ultrapassar 30 °C, mantendo a aquisição durante o acionamento. Os objetivos específicos compreendem a interpretação do ADC, a modelagem do sensor, a filtragem por média aritmética, a geração de pulsos STEP, a eliminação de esperas bloqueantes e a validação incremental dos subsistemas.

## 2. Materiais e ambiente experimental

| Componente | Especificação / função |
|---|---|
| ESP32 DevKitC V4 | Microcontrolador; aquisição, processamento e controle |
| Sensor analógico NTC | 10 kΩ a 25 °C, Beta 3950 K, resistor fixo de 10 kΩ |
| A4988 | Driver de motor bipolar, interface STEP/DIR/ENABLE |
| Motor de passo bipolar | Atuador representativo; 200 passos/revolução em passo completo |
| Wokwi | Ambiente de simulação |
| Arduino-ESP32 / C++ | Framework e linguagem do firmware |
| Monitor serial | Observação dos resultados a 115200 bit/s |

Não foi necessário utilizar relé: o A4988 realiza o acionamento das bobinas por meio de estágios de potência próprios.

## 3. Arquitetura e montagem

```mermaid
flowchart TD
    N[NTC e divisor de tensão] --> A[ADC1 - GPIO34]
    A --> B[Conversão ADC - tensão - resistência - temperatura]
    B --> C[Média de 30 amostras]
    C --> D[Controlador ON/OFF]
    C --> S[Monitor serial]
    D --> E[Geração de STEP e controle ENABLE]
    E --> F[A4988]
    F --> G[Motor bipolar]
```

### 3.1. Conexões utilizadas

| Origem | Destino |
|---|---|
| ESP32 3V3 | NTC VCC; A4988 VDD, RESET e SLEEP |
| ESP32 GND | NTC GND; A4988 GND, MS1, MS2 e MS3 |
| NTC OUT | ESP32 GPIO34 |
| ESP32 GPIO25 | A4988 STEP |
| ESP32 GPIO26 | A4988 DIR |
| ESP32 GPIO27 | A4988 ENABLE |
| A4988 1A / 1B | Motor A− / A+ |
| A4988 2A / 2B | Motor B+ / B− |

O GPIO34 pertence ao ADC1 e é exclusivamente de entrada. A conexão das bobinas preserva os pares 1A/1B e 2A/2B; a polaridade influencia o sentido de rotação. MS1–MS3 em nível baixo selecionam passo completo. RESET e SLEEP em nível alto mantêm o driver operacional. ENABLE é ativo em nível baixo.

A montagem refere-se à simulação: o terminal VMOT não é utilizado pelo modelo Wokwi. Em hardware real, o A4988 requer alimentação de potência adequada (tipicamente 8–35 V conforme o componente), referência de terra comum, desacoplamento próximo à alimentação, ajuste do limite de corrente e compatibilidade com o motor. Não se deve conectar ou desconectar as bobinas com o driver energizado.

## 4. Fundamentação teórica

### 4.1. Termistor e divisor resistivo

O NTC (*Negative Temperature Coefficient*) apresenta resistência decrescente com o aumento da temperatura. O modelo simulado possui um resistor fixo ligado à alimentação e o NTC ligado ao terra, com a saída analógica no ponto intermediário. Assim:

$$V_{out}=V_{CC}\frac{R_{NTC}}{R_f+R_{NTC}}$$

Isolando a resistência:

$$R_{NTC}=R_f\frac{V_{out}}{V_{CC}-V_{out}}$$

### 4.2. Conversão analógico-digital

O ESP32 utiliza ADC de aproximações sucessivas (SAR). Para a resolução configurada de 12 bits, existem 4096 códigos possíveis, de 0 a 4095. No modelo ideal empregado no simulador:

$$V_{out}=\frac{D}{4095}\times3,3$$

onde D é o código digital. A escala nominal por incremento é aproximadamente 0,806 mV. Essa aproximação não constitui uma calibração do ADC físico: referência interna, atenuação, não linearidade e tolerâncias precisam ser consideradas em uma implementação real.

### 4.3. Equação Beta

A relação entre resistência e temperatura absoluta é modelada por:

$$R(T)=R_0 e^{B(1/T-1/T_0)}$$

Invertendo a expressão e convertendo para Celsius:

$$T_C=\left(\frac{1}{T_0}+\frac{1}{B}\ln\frac{R_{NTC}}{R_0}\right)^{-1}-273,15$$

Parâmetros: R₀ = 10.000 Ω, T₀ = 298,15 K e B = 3950 K. Os extremos do ADC são tratados como inválidos para evitar singularidades matemáticas.

### 4.4. Amostragem e processamento digital

A aquisição ocorre nominalmente a cada 100 ms (10 Hz). A cada 30 tentativas é produzido um resultado, desde que todas as leituras sejam válidas:

$$\overline{T}[k]=\frac{1}{30}\sum_{i=1}^{30}T_i$$

A média é calculada sobre temperaturas já convertidas, pois a transformação ADC–temperatura é não linear. Trata-se de média por blocos não sobrepostos, e não de média móvel. O período nominal entre resultados é 3 s. A filtragem atenua variações transitórias, mas introduz latência e pode ocultar picos térmicos.

### 4.5. Acionamento do motor

O motor bipolar possui duas bobinas independentes. O A4988 controla a corrente e a sequência de excitação por meio de pontes H. Cada borda de subida de STEP solicita um passo; DIR determina o sentido e ENABLE controla a habilitação das saídas de potência.

Em passo completo, considerando 1,8° por passo, são necessários 200 passos por revolução. Alternando STEP a cada 2500 µs, obtém-se um período nominal de 5 ms, frequência de 200 Hz e velocidade de 60 RPM:

$$RPM=\frac{60f_{STEP}}{200}$$

### 4.6. Controle ON/OFF

A decisão é atualizada somente após o processamento de um bloco:

- Média superior a 30 °C: habilitar o driver e gerar pulsos STEP.
- Média igual ou inferior a 30 °C: desabilitar o driver e manter STEP em LOW.
- Bloco inválido: desabilitar o atuador, conforme a política didática adotada.

O último caso não constitui uma estratégia universal de segurança; em aplicações de refrigeração, desligar diante de falha pode ser inadequado.

## 5. Metodologia e evolução do firmware

O desenvolvimento seguiu uma abordagem incremental, com testes isolados antes da integração.

| Etapa | Implementação e aprendizado |
|---|---|
| 1 | Montagem do ESP32 e NTC; aquisição do código ADC bruto |
| 2 | Conversão do código digital em tensão |
| 3 | Determinação da resistência do termistor |
| 4 | Conversão pela equação Beta e validação da temperatura |
| 5 | Aquisição bloqueante de 30 amostras com `for` e `delay(100)` |
| 6 | Média aritmética e controle lógico ON/OFF pelo monitor serial |
| 7 | Estudo do motor bipolar e montagem do A4988; correção dos pares de bobinas |
| 8 | Teste isolado do motor com `delayMicroseconds(2500)` |
| 9 | Experimento de temporização com `millis()` e contagem de iterações |
| 10 | Geração não bloqueante de STEP com `micros()` |
| 11 | Aquisição não bloqueante com acumuladores e contadores persistentes |
| 12 | Integração do sensor, controlador, atuador e monitoramento serial |

Durante a conversão Beta, identificou-se um conflito entre a constante `T0` e um identificador do núcleo Arduino-ESP32. A constante foi renomeada para `TEMPERATURA_REF_K`. Uma leitura anômala de −269,15 °C também foi observada durante a depuração; a revisão da expressão e dos identificadores restabeleceu resultados coerentes com o simulador.

Na versão bloqueante, a aquisição de 30 amostras ocupava o fluxo principal por aproximadamente 3 s. A geração de STEP também dependia de esperas explícitas. Essas abordagens eram adequadas aos testes isolados, mas não à integração. A solução adotada foi preservar o estado entre chamadas e executar cada atividade somente quando seu intervalo temporal fosse atingido.

## 6. Arquitetura do firmware final

```cpp
void loop() {
    atualizarMotor();
    atualizarSensor();
}
```

| Função | Responsabilidade |
|---|---|
| `lerTemperatura()` | Aquisição ADC, validação e conversão Beta |
| `atualizarSensor()` | Escalonamento por `millis()`, contagem e acumulação |
| `processarAmostras()` | Validação do bloco, cálculo da média, controle e reinicialização |
| `controlarVentilacao()` | Atualização do estado e habilitação/desabilitação do driver |
| `atualizarMotor()` | Geração periódica de STEP por `micros()` |
| `exibirEstado()` | Registro de tempo, média, validade e comando |
| `setup()` | Inicialização das interfaces e estado desligado |

```mermaid
stateDiagram-v2
    [*] --> Desligado
    Desligado --> Ligado: média válida > 30 °C
    Ligado --> Desligado: média <= 30 °C ou inválida
    Ligado --> Ligado: média válida > 30 °C
    Desligado --> Desligado: média <= 30 °C ou inválida
```

O controlador modifica os pinos apenas quando há transição de estado. O atuador permanece habilitado entre decisões consecutivas, enquanto o sensor continua sendo atualizado. A diferença entre contadores temporais sem sinal é utilizada para verificar intervalos, inclusive diante do transbordamento normal do contador, desde que as verificações ocorram regularmente.

| Atividade | Intervalo nominal | Frequência |
|---|---:|---:|
| Transição STEP | 2,5 ms | 400 Hz |
| Pulso STEP completo | 5 ms | 200 Hz |
| Aquisição NTC | 100 ms | 10 Hz |
| Média e decisão | 3 s | 0,333 Hz |

A arquitetura é um *superloop* cooperativo multitaxa. Não foram criadas tarefas FreeRTOS próprias nem empregados temporizadores de hardware para STEP. A ausência de `delay()` não garante tempo real estrito: ADC, cálculos e comunicação serial ainda consomem tempo de execução.

## 7. Resultados experimentais

Os dados desta seção foram obtidos dos registros de simulação fornecidos durante o desenvolvimento. Não representam medições em bancada física.

### 7.1. Conversão analógica

| ADC | Temperatura calculada |
|---:|---:|
| 2093 | 24,00 °C |
| 1109 | 49,09 °C |
| 2501 | 15,20 °C |
| 2157 | 22,61 °C |
| 2057 | 24,79 °C |
| 2125 | 23,31 °C |
| 2089 | 24,09 °C |

Para ADC 2093, o registro intermediário apresentou aproximadamente 1,6867 V e 10.454,54 Ω. Os resultados demonstram a relação inversa entre resistência do NTC e temperatura, dentro do modelo utilizado.

### 7.2. Testes do motor e temporização

| Estratégia | Tempo simulado | Passos | Frequência média estimada | RPM estimada | Desvio do nominal |
|---|---:|---:|---:|---:|---:|
| Bloqueante | 55,513 s | 10.921 | 196,73 Hz | 59,02 | 1,64% |
| Não bloqueante | 10 s | 1.932 | 193,20 Hz | 57,96 | 3,40% |

O teste com `millis()` apresentou aproximadamente 80,7 mil iterações por segundo após o primeiro intervalo, equivalente a cerca de 12,4 µs por iteração naquele firmware específico. Essa medida não representa o tempo de uma instrução do processador nem o desempenho do firmware integrado.

A rotação contínua foi confirmada no teste isolado não bloqueante. As frequências foram estimadas pela razão passos/tempo total, incluindo possíveis atrasos de inicialização. Como as durações dos testes diferem, não é possível atribuir a diferença observada exclusivamente à estratégia de temporização.

### 7.3. Aquisição não bloqueante

| Bloco | Média serial | Média recalculada das amostras impressas | Válidas |
|---:|---:|---:|---:|
| 1 | 24,00 °C | 24,00 °C | 30/30 |
| 2 | 29,36 °C | 29,36 °C | 30/30 |
| 3 | 20,21 °C | 20,21 °C | 30/30 |
| 4 | 20,04 °C | 20,04 °C | 30/30 |
| 5 | 19,40 °C | 19,40 °C | 30/30 |

Os cinco blocos completos foram conferidos independentemente a partir dos valores impressos, com arredondamento a duas casas decimais. No segundo bloco, 12 leituras de 24 °C foram seguidas por 18 leituras variáveis, incluindo um pico de 65,29 °C. Apenas seis amostras superaram 30 °C e a média foi 29,36 °C. Isso ilustra a atenuação de eventos transitórios pelo processamento em blocos. O contador retornou a 1 após cada bloco.

### 7.4. Primeiro ensaio integrado

Foram processados 15 blocos, totalizando 450 leituras válidas. Os nove primeiros apresentaram 24,00 °C; as médias seguintes foram 24,79 °C, 25,60 °C e quatro resultados de 32,89 °C. O comando de ventilação passou para ligado em 36,501 s e permaneceu assim até o último registro, em 45,501 s. Todos os intervalos entre resultados foram de 3000 ms na resolução do registro serial.

### 7.5. Segundo ensaio integrado: aquecimento e resfriamento

| Tempo (s) | Média (°C) | Válidas | Comando |
|---:|---:|---:|---|
| 3,501 | 24,00 | 30/30 | OFF |
| 6,501 | 24,00 | 30/30 | OFF |
| 9,501 | 24,00 | 30/30 | OFF |
| 12,501 | 40,95 | 30/30 | ON |
| 15,501 | 46,11 | 30/30 | ON |
| 18,501 | 46,11 | 30/30 | ON |
| 21,501 | 46,11 | 30/30 | ON |
| 24,501 | 23,60 | 30/30 | OFF |
| 27,501 | 6,39 | 30/30 | OFF |
| 30,501 | 6,39 | 30/30 | OFF |

```mermaid
xychart-beta
    title "Segundo ensaio integrado"
    x-axis "Tempo (s)" [3.501, 6.501, 9.501, 12.501, 15.501, 18.501, 21.501, 24.501, 27.501, 30.501]
    y-axis "Temperatura (°C)" 0 --> 50
    line [24, 24, 24, 40.95, 46.11, 46.11, 46.11, 23.60, 6.39, 6.39]
    line [30, 30, 30, 30, 30, 30, 30, 30, 30, 30]
```

A primeira linha representa as médias experimentais e a segunda, o limiar de controle. O comando permaneceu ligado por aproximadamente 12 s. A 200 Hz nominais, seriam esperados 2400 passos ou 12 revoluções; o deslocamento integrado não foi medido. O processamento de temperatura permaneceu regular durante o período comandado como ligado.

### 7.6. Síntese da validação

| Critério | Evidência / situação |
|---|---|
| Aquisição e conversão ADC | Validada no modelo simulado |
| Média de 30 amostras | Conferida nos cinco blocos completos do teste isolado |
| Rotação não bloqueante | Confirmada em teste isolado |
| Comando acima de 30 °C | Confirmado nos ensaios integrados |
| Comando de desligamento abaixo de 30 °C | Confirmado no segundo ensaio |
| Aquisição durante comando ON | Confirmada por registros periódicos |
| Rotação e parada efetivas durante integração | Sem confirmação visual registrada |
| Comportamento exatamente em 30 °C | Implementado, sem teste específico registrado |
| Tratamento de falhas | Implementado, sem injeção de falha registrada |
| Jitter dos pulsos integrados | Não medido |

## 8. Reprodução do experimento

1. Crie um projeto ESP32 DevKitC V4 no [Wokwi](https://wokwi.com/).
2. Adicione o sensor analógico NTC, o A4988 e o motor bipolar; reproduza as conexões da seção 3.
3. Insira o firmware integrado no `sketch.ino` e inicie a simulação.
4. Abra o monitor serial a 115200 bit/s. Com o NTC em 24 °C, observe a média e o comando OFF.
5. Eleve a temperatura para aproximadamente 45 °C e aguarde até dois períodos de bloco; verifique o comando ON e a rotação.
6. Mantenha a temperatura elevada e observe a continuidade dos registros. Reduza para 20 °C e verifique o comando OFF e a parada.
7. Repita o ciclo e registre o contador de passos e os tempos de transição, caso deseje complementar a validação.

Exemplo de saída efetivamente registrada:

```text
Tempo: 12501 ms
Temperatura media: 40.95 C
Temperatura limite: 30.00 C
Amostras validas: 30/30
Ventilacao: LIGADA
============================
Tempo: 24501 ms
Temperatura media: 23.60 C
Temperatura limite: 30.00 C
Amostras validas: 30/30
Ventilacao: DESLIGADA
```

Estrutura mínima sugerida para publicação:

```text
esp32-embedded-thermal-control/
├── README.md
├── sketch.ino
└── diagram.json
```

A estrutura é uma recomendação de organização; não implica que um repositório remoto tenha sido criado ou inspecionado.

## 9. Discussão, limitações e trabalhos futuros

O resultado central é a separação temporal e funcional entre aquisição e atuação, sem esperas explícitas no fluxo principal. A regularidade de 3 s dos resultados integrados demonstra a continuidade do processamento térmico. Entretanto, o registro serial não mede diretamente o sinal STEP nem comprova a movimentação do motor na integração. A simulação também não estabelece uma relação física entre o movimento do motor e a temperatura do NTC: o perfil térmico é imposto pelo usuário. Portanto, não foi validada uma malha térmica física fechada.

A implementação atual utiliza um único limiar, podendo apresentar comutações sucessivas próximo de 30 °C. Como evolução, foi discutida uma banda de histerese de 2 °C, com acionamento acima de 30 °C e desligamento em 28 °C ou menos. Essa estratégia foi apenas estudada conceitualmente e não integra a versão final executada. Outras possibilidades incluem média móvel, calibração física do ADC, máquina de estados explícita para falhas, modularização em arquivos `.h` e `.cpp`, geração de STEP por temporizador ou RMT, tarefas FreeRTOS e telemetria MQTT/HTTP. Essas propostas não são funcionalidades entregues.

## 10. Conclusão

O desenvolvimento demonstrou a viabilidade de integrar instrumentação analógica, processamento digital e acionamento de um motor de passo em uma arquitetura cooperativa baseada no ESP32. A evolução incremental permitiu identificar limitações das rotinas bloqueantes, corrigir problemas de implementação e estabelecer evidências experimentais para cada subsistema. Os dois ensaios integrados confirmaram a coerência dos comandos ON/OFF e a continuidade da aquisição, com 750 amostras válidas reportadas no conjunto dos ensaios. A implementação atende à lógica central da atividade adaptada, ressalvadas as verificações físicas e temporais ainda pendentes.

## 11. Referências técnicas

- AROCA, Rafael. *Sistemas Embarcados & Microcontroladores*, aula 3. DC-UFSCar, março de 2021. Atividade didática que motivou a adaptação.
- ESPRESSIF SYSTEMS. [ESP32 Series Datasheet](https://www.espressif.com/sites/default/files/documentation/esp32_datasheet_en.pdf).
- ESPRESSIF SYSTEMS. [ESP32 Technical Reference Manual](https://www.espressif.com/sites/default/files/documentation/esp32_technical_reference_manual_en.pdf).
- ESPRESSIF SYSTEMS. [Arduino-ESP32 ADC API](https://docs.espressif.com/projects/arduino-esp32/en/latest/api/adc.html).
- WOKWI. [Analog Temperature Sensor (NTC)](https://docs.wokwi.com/parts/wokwi-ntc-temperature-sensor).
- WOKWI. [A4988 Stepper Motor Driver](https://docs.wokwi.com/parts/wokwi-a4988).
- WOKWI. [Bipolar Stepper Motor](https://docs.wokwi.com/parts/wokwi-stepper-motor).

As referências são indicadas para fundamentação e reprodução; não houve nova consulta externa durante a redação deste README.
