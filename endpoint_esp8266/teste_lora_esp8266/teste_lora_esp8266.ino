#include "RadioCampo.h"
#include "DiagnosticoLoRa.h"
#include <DHT.h>  // Biblioteca "DHT sensor library" (Adafruit) + "Adafruit Unified Sensor"

#if !defined(ARDUINO_ARCH_ESP8266)
#error "Selecione sua placa ESP8266 NodeMCU ou D1 mini."
#endif

constexpr int PIN_NSS = 15, PIN_RESET = 4, PIN_DIO0 = 5, PIN_LED = 16;
constexpr int PIN_DHT = 2;  // D4 (GPIO2): dados do DHT11, com resistor de 10 kOhm para 3V3
constexpr long FREQUENCIA_HZ = 433000000L;
constexpr uint32_t MEIO_PERIODO_LED_MS = 500;
constexpr uint32_t INTERVALO_MS = 10000, PERDA_MS = 35000;
// Substitua pelos valores do Monitor Serial medidos no seu solo.
constexpr int ADC_SECO = 800;
constexpr int ADC_UMIDO = 400;
constexpr bool CALIBRADO = ADC_SECO >= 0 && ADC_SECO <= 1023 && ADC_UMIDO >= 0 &&
                           ADC_UMIDO <= 1023 && ADC_SECO != ADC_UMIDO;

Quadro leitura = {{'M', 'C'}, PROTOCOLO_VERSAO, 'D', 0, 0, 255, SEM_TEMPERATURA, 255};
DHT dht(PIN_DHT, DHT11);
uint32_t falhasDht = 0;
uint32_t ultimoEnvio, ultimoAck;
bool enlace = false;
bool aguardaAck = false;

// O DHT11 aceita uma leitura por segundo; o envio a cada 10 s fica bem acima disso.
void lerDht() {
  const float temperatura = dht.readTemperature();
  const float umidadeAr = dht.readHumidity();
  if (isnan(temperatura) || isnan(umidadeAr)) {
    leitura.temperatura = SEM_TEMPERATURA;
    leitura.umidadeAr = 255;
    if (falhasDht++ % 6 == 0) {  // no maximo um aviso por minuto
      Serial.printf("[LOG][ESP8266] DHT11 sem resposta em D4 (GPIO%d). Confira 3V3, GND, dados e o resistor de 10 kOhm.\n", PIN_DHT);
    }
    return;
  }
  falhasDht = 0;
  leitura.temperatura = static_cast<int16_t>(lroundf(temperatura * 10));
  leitura.umidadeAr = static_cast<uint8_t>(constrain(lroundf(umidadeAr), 0L, 100L));
}

void enviarLeitura() {
  unsigned soma = 0;
  for (int i = 0; i < 8; ++i) {
    soma += analogRead(A0);
    delay(3);
  }
  leitura.adc = (soma + 4) / 8;
  ++leitura.sequencia;
  if (CALIBRADO) {
    long percentual = map(leitura.adc, ADC_SECO, ADC_UMIDO, 0, 100);
    leitura.umidade = constrain(percentual, 0L, 100L);
  }
  lerDht();
  aguardaAck = transmitir(leitura, PIN_NSS);
  Serial.printf("TX #%lu  ADC=%u", (unsigned long)leitura.sequencia, leitura.adc);
  if (CALIBRADO) Serial.printf("  umidade=%u%%", leitura.umidade);
  else Serial.print(F("  aguardando calibracao"));
  if (leitura.temperatura != SEM_TEMPERATURA) Serial.printf("  T=%.1f C  UR_ar=%u%%", leitura.temperatura / 10.0f, leitura.umidadeAr);
  else Serial.print(F("  T=sem DHT11"));
  Serial.println(aguardaAck ? F("") : F("  falha no radio"));
}

void setup() {
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, HIGH);
  Serial.begin(115200);
  Serial.println(F("\nMudaControl ESP8266 | sensor de campo"));
  Serial.println(F("Digite 'd' no Monitor Serial para o diagnostico do radio LoRa."));
  dht.begin();
  Serial.printf("DHT11 no pino D4 (GPIO%d).\n", PIN_DHT);
  while (!iniciarRadio(PIN_NSS, PIN_RESET, PIN_DIO0, FREQUENCIA_HZ)) {
    Serial.println(F("Falha ao iniciar LoRa. Verifique SPI e alimentacao (ou digite 'd' para o diagnostico)."));
    // Indica falta de enlace durante os cinco segundos entre tentativas de SPI.
    for (int piscada = 0; piscada < 5; ++piscada) {
      digitalWrite(PIN_LED, HIGH);
      delay(MEIO_PERIODO_LED_MS);
      digitalWrite(PIN_LED, LOW);
      delay(MEIO_PERIODO_LED_MS);
      diag::verificarComandoSerial();
    }
  }
  ultimoEnvio = millis() - INTERVALO_MS;
}

void loop() {
  diag::verificarComandoSerial();  // 'd' entra no diagnostico; 'q' la dentro reinicia a placa
  const uint32_t agora = millis();
  const uint8_t flags = lerRegistroRadio(PIN_NSS, 0x12);
  if (flags != 0xFF && (flags & 0x40)) {
    Quadro ack;
    if (lerQuadro(ack, 'A', flags)) {
      if (aguardaAck && ack.sequencia == leitura.sequencia && ack.adc == leitura.adc && ack.umidade == leitura.umidade) {
        ultimoAck = agora;
        aguardaAck = false;
        enlace = true;
        Serial.printf("ACK #%lu recebido do gateway\n", (unsigned long)ack.sequencia);
      } else {
        Serial.printf("[LOG][ESP8266][%lu ms] ACK_INESPERADO pendente=%u seq_tx=%lu seq_ack=%lu adc_tx=%u adc_ack=%u umid_tx=%u umid_ack=%u\n",
                      millis(), aguardaAck, (unsigned long)leitura.sequencia, (unsigned long)ack.sequencia,
                      leitura.adc, ack.adc, leitura.umidade, ack.umidade);
      }
    }
  }
  if (agora - ultimoAck >= PERDA_MS) enlace = false;
  digitalWrite(PIN_LED, enlace || (agora / MEIO_PERIODO_LED_MS) % 2 == 0);
  if (agora - ultimoEnvio >= INTERVALO_MS) {
    if (aguardaAck) {
      Serial.printf("[LOG][ESP8266] Sem confirmacao para seq=%lu antes do proximo envio.\n", (unsigned long)leitura.sequencia);
      logEstadoRadio("ACK_AUSENTE", PIN_NSS);
    }
    ultimoEnvio = agora;
    enviarLeitura();
  }
  delay(1);
}
