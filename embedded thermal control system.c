
#include <math.h>

// ==========================================
// 1. CONFIGURACAO DO HARDWARE
// ==========================================

const int PINO_NTC = 34;

const int PINO_STEP = 25;
const int PINO_DIR = 26;
const int PINO_ENABLE = 27;

// ==========================================
// 2. PARAMETROS DO ADC
// ==========================================

const int ADC_MAX = 4095;

const float VCC = 3.3f;
const float TENSAO_ESCALA = 3.3f;

// ==========================================
// 3. PARAMETROS DO NTC
// ==========================================

const float R_FIXO = 10000.0f;
const float RESISTENCIA_REF = 10000.0f;
const float TEMPERATURA_REF_K = 298.15f;
const float BETA_NTC = 3950.0f;

// ==========================================
// 4. PARAMETROS DE AMOSTRAGEM
// ==========================================

const int NUM_AMOSTRAS = 30;

const unsigned long INTERVALO_AMOSTRAGEM = 100;

// ==========================================
// 5. PARAMETROS DE CONTROLE
// ==========================================

const float TEMPERATURA_LIMITE = 30.0f;

const unsigned long INTERVALO_STEP = 2500;

// ==========================================
// 6. ESTADO DO SUBSISTEMA SENSOR
// ==========================================

unsigned long tempoAnteriorSensor = 0;

float somaTemperaturas = 0.0f;
float temperaturaMedia = NAN;

int contadorAmostras = 0;
int amostrasValidas = 0;

// ==========================================
// 7. ESTADO DO SUBSISTEMA ATUADOR
// ==========================================

unsigned long tempoAnteriorStep = 0;

bool estadoStep = LOW;
bool ventilacaoAtiva = false;

// ==========================================
// 8. CONVERSAO ADC PARA TEMPERATURA
// ==========================================

float lerTemperatura() {

    int valorADC = analogRead(PINO_NTC);

    if (valorADC <= 0 || valorADC >= ADC_MAX) {
        return NAN;
    }

    float tensao =
        (valorADC * TENSAO_ESCALA) / ADC_MAX;

    float resistenciaNTC =
        (R_FIXO * tensao) / (VCC - tensao);

    float razao =
        resistenciaNTC / RESISTENCIA_REF;

    float logaritmo = logf(razao);

    float termo1 =
        1.0f / TEMPERATURA_REF_K;

    float termo2 =
        logaritmo / BETA_NTC;

    float temperaturaKelvin =
        1.0f / (termo1 + termo2);

    return temperaturaKelvin - 273.15f;
}

// ==========================================
// 9. CONTROLE DA VENTILACAO
// ==========================================

void controlarVentilacao() {

    bool novoEstado =
        isfinite(temperaturaMedia) &&
        temperaturaMedia > TEMPERATURA_LIMITE;

    // Nenhuma mudanca de estado

    if (novoEstado == ventilacaoAtiva) {
        return;
    }

    ventilacaoAtiva = novoEstado;

    if (ventilacaoAtiva) {

        // Inicializa o sinal STEP

        estadoStep = LOW;

        digitalWrite(PINO_STEP, LOW);

        // Habilita o driver

        digitalWrite(PINO_ENABLE, LOW);

        tempoAnteriorStep = micros();

    } else {

        // Desabilita o driver

        digitalWrite(PINO_ENABLE, HIGH);

        estadoStep = LOW;

        digitalWrite(PINO_STEP, LOW);
    }
}

// ==========================================
// 10. ATUALIZACAO DO MOTOR
// ==========================================

void atualizarMotor() {

    if (!ventilacaoAtiva) {
        return;
    }

    unsigned long tempoAtual = micros();

    if (tempoAtual - tempoAnteriorStep
        >= INTERVALO_STEP) {

        tempoAnteriorStep = tempoAtual;

        estadoStep = !estadoStep;

        digitalWrite(PINO_STEP, estadoStep);
    }
}

// ==========================================
// 11. MONITORAMENTO SERIAL
// ==========================================

void exibirEstado() {

    Serial.println("============================");

    Serial.print("Tempo: ");
    Serial.print(millis());
    Serial.println(" ms");

    Serial.print("Temperatura media: ");

    if (isfinite(temperaturaMedia)) {

        Serial.print(temperaturaMedia, 2);
        Serial.println(" C");

    } else {

        Serial.println("INVALIDA");
    }

    Serial.print("Temperatura limite: ");
    Serial.print(TEMPERATURA_LIMITE, 2);
    Serial.println(" C");

    Serial.print("Amostras validas: ");
    Serial.print(amostrasValidas);
    Serial.print("/");
    Serial.println(NUM_AMOSTRAS);

    Serial.print("Ventilacao: ");

    if (ventilacaoAtiva) {
        Serial.println("LIGADA");
    } else {
        Serial.println("DESLIGADA");
    }

    Serial.println("============================");
}

// ==========================================
// 12. PROCESSAMENTO DAS AMOSTRAS
// ==========================================

void processarAmostras() {

    if (amostrasValidas == NUM_AMOSTRAS) {

        temperaturaMedia =
            somaTemperaturas / amostrasValidas;

    } else {

        temperaturaMedia = NAN;
    }

    // Atualiza o controlador

    controlarVentilacao();

    // Apresenta os resultados

    exibirEstado();

    // Reinicia o bloco

    somaTemperaturas = 0.0f;
    contadorAmostras = 0;
    amostrasValidas = 0;
}

// ==========================================
// 13. AQUISICAO NAO BLOQUEANTE
// ==========================================

void atualizarSensor() {

    unsigned long tempoAtual = millis();

    if (tempoAtual - tempoAnteriorSensor
        >= INTERVALO_AMOSTRAGEM) {

        tempoAnteriorSensor = tempoAtual;

        float temperatura = lerTemperatura();

        contadorAmostras++;

        if (isfinite(temperatura)) {

            somaTemperaturas += temperatura;

            amostrasValidas++;
        }

        if (contadorAmostras >= NUM_AMOSTRAS) {

            processarAmostras();
        }
    }
}

// ==========================================
// 14. INICIALIZACAO DO SISTEMA
// ==========================================

void setup() {

    Serial.begin(115200);

    analogReadResolution(12);

    pinMode(PINO_STEP, OUTPUT);
    pinMode(PINO_DIR, OUTPUT);
    pinMode(PINO_ENABLE, OUTPUT);

    // Estado inicial seguro para o experimento

    digitalWrite(PINO_ENABLE, HIGH);
    digitalWrite(PINO_STEP, LOW);
    digitalWrite(PINO_DIR, HIGH);

    tempoAnteriorSensor = millis();

    Serial.println("Sistema embarcado de controle termico");
    Serial.println("Inicializacao concluida");
}

// ==========================================
// 15. PROGRAMA PRINCIPAL
// ==========================================

void loop() {

    atualizarMotor();

    atualizarSensor();
}
