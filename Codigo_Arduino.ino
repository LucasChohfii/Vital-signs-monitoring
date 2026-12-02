#include <Wire.h>
#include "MAX30105.h"
#include "heartRate.h" // Adicionado: detector real de picos da própria biblioteca
#include <LiquidCrystal_I2C.h>

LiquidCrystal_I2C lcd(0x27, 16, 2);
MAX30105 particleSensor;

// Variáveis para cálculo real de BPM (média das últimas 4 batidas)
const byte RATE_SIZE = 4;
byte rates[RATE_SIZE];
byte rateSpot = 0;
long lastBeat = 0;
float beatsPerMinute = 0;
int beatAvg = 0;

// Variáveis para cálculo real de SpO2 (componentes AC e DC)
double avered = 0;
double aveir = 0;
double sumirrms = 0;
double sumredrms = 0;
int i = 0;
int Num = 100; // Amostras por janela de cálculo de SpO2
float SPO2 = 0;
double frate = 0.95; // Filtro passa-baixa para isolar sinal contínuo (DC)

// Controle de tempo sem travar o loop (substitui o delay(1000))
unsigned long ultimoEnvio = 0;
bool dedoPresente = false;

void setup() {
    Serial.begin(9600);

    lcd.init();
    lcd.backlight();
    lcd.setCursor(0, 0);
    lcd.print("-  Pulse Ox");
    lcd.setCursor(0, 1);
    lcd.print("   MAX30102");
    delay(2000);

    if (!particleSensor.begin(Wire, I2C_SPEED_FAST)) {
        Serial.println("Sensor não detectado!");
        lcd.clear();
        lcd.setCursor(0, 0);
        lcd.print("Sensor Error!");
        while (1);
    }

    particleSensor.setup();
    particleSensor.setPulseAmplitudeRed(0x3F);
    particleSensor.setPulseAmplitudeIR(0x7F);
    
    lcd.clear();
}

void loop() {
    long irValue = particleSensor.getIR();
    long redValue = particleSensor.getRed();

    // Verifica se o dedo está posicionado
    if (irValue < 50000) {
        if (dedoPresente) {
            // Reseta os valores ao tirar o dedo
            beatsPerMinute = 0;
            beatAvg = 0;
            SPO2 = 0;
            avered = 0;
            aveir = 0;
            sumredrms = 0;
            sumirrms = 0;
            i = 0;

            lcd.clear();
            lcd.setCursor(0, 0);
            lcd.print("Coloque o dedo");
            dedoPresente = false;
        }
        return; // Volta rápido sem delay()
    }

    // Se acabou de colocar o dedo, limpa a mensagem anterior
    if (!dedoPresente) {
        lcd.clear();
        lcd.setCursor(0, 0);
        lcd.print("Medindo...");
        dedoPresente = true;
    }

    // 1. DETECÇÃO REAL DE BATIMENTO (BPM)
    if (checkForBeat(irValue) == true) {
        long delta = millis() - lastBeat;
        lastBeat = millis();

        beatsPerMinute = 60 / (delta / 1000.0);

        // Filtra leituras absurdas causadas por movimento do dedo
        if (beatsPerMinute < 255 && beatsPerMinute > 20) {
            rates[rateSpot++] = (byte)beatsPerMinute;
            rateSpot %= RATE_SIZE;

            beatAvg = 0;
            for (byte x = 0; x < RATE_SIZE; x++) {
                beatAvg += rates[x];
            }
            beatAvg /= RATE_SIZE;
        }
    }

    // 2. CÁLCULO REAL DE SpO2 (AC/DC RMS)
    double fred = (double)redValue;
    double fir = (double)irValue;
    avered = avered * frate + fred * (1.0 - frate);
    aveir = aveir * frate + fir * (1.0 - frate);
    sumredrms += (fred - avered) * (fred - avered);
    sumirrms += (fir - aveir) * (fir - aveir);
    i++;

    if (i >= Num) {
        double R = (sqrt(sumredrms) / avered) / (sqrt(sumirrms) / aveir);
        float spo2Calculado = 110.0 - 25.0 * R; // Fórmula clássica calibrada

        if (spo2Calculado > 100.0) spo2Calculado = 100.0;
        if (spo2Calculado < 70.0) spo2Calculado = 0.0; // Ignora ruído inválido

        SPO2 = spo2Calculado;
        sumredrms = 0.0;
        sumirrms = 0.0;
        i = 0;
    }

    // 3. ATUALIZA LCD E ENVIA VIA SERIAL/BLUETOOTH A CADA 1 SEGUNDO (SEM TRAVAR)
    if (millis() - ultimoEnvio >= 1000) {
        ultimoEnvio = millis();

        // Exibe no LCD sem dar lcd.clear() toda hora (evita piscar a tela)
        lcd.setCursor(0, 0);
        lcd.print("BPM: ");
        if (beatAvg > 0) {
            lcd.print((float)beatAvg, 1);
            lcd.print("    ");
        } else {
            lcd.print("Calc... ");
        }

        lcd.setCursor(0, 1);
        lcd.print("SpO2: ");
        if (SPO2 > 0) {
            lcd.print(SPO2, 1);
            lcd.print("%   ");
        } else {
            lcd.print("Calc... ");
        }

        Serial.print("BPM: ");
        Serial.print((float)beatAvg, 1);
        Serial.print(", SpO2: ");
        Serial.println(SPO2, 1);
    }
}
