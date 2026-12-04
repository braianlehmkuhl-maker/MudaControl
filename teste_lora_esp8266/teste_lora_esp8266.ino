#include "RadioCampo.h"

#if !defined(ARDUINO_ARCH_ESP8266)
#error "Selecione sua placa ESP8266 NodeMCU ou D1 mini."
#endif

constexpr int PIN_NSS = 15, PIN_RESET = 4, PIN_DIO0 = 5, PIN_LED = 16;
constexpr long FREQUENCIA_HZ = 433000000L;
constexpr uint32_t INTERVALO_MS = 10000, PERDA_MS = 35000;
// Substitua pelos valores do Monitor Serial medidos no seu solo.
constexpr int ADC_SECO = 800;
constexpr int ADC_UMIDO = 400;
constexpr bool CALIBRADO = ADC_SECO >= 0 && ADC_SECO <= 1023 && ADC_UMIDO >= 0 &&
                           ADC_UMIDO <= 1023 && ADC_SECO != ADC_UMIDO;

Quadro leitura = {{'M', 'C'}, 1, 'D', 0, 0, 255};
uint32_t ultimoEnvio, ultimoAck;
bool enlace = false;
bool aguardaAck = false;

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
  aguardaAck = transmitir(leitura, PIN_NSS);
  Serial.printf("TX #%lu  ADC=%u", (unsigned long)leitura.sequencia, leitura.adc);
  if (CALIBRADO) Serial.printf("  umidade=%u%%", leitura.umidade);
  else Serial.print(F("  aguardando calibracao"));
  Serial.println(aguardaAck ? F("") : F("  falha no radio"));
}

void setup() {
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, HIGH);
  Serial.begin(115200);
  while (!iniciarRadio(PIN_NSS, PIN_RESET, PIN_DIO0, FREQUENCIA_HZ)) {
    Serial.println(F("Falha ao iniciar LoRa. Verifique SPI e alimentacao."));
    delay(5000);
  }
  ultimoEnvio = millis() - INTERVALO_MS;
}

void loop() {
  const uint32_t agora = millis();
  if (pacoteDisponivel(PIN_NSS)) {
    Quadro ack;
    if (lerQuadro(ack, 'A') && aguardaAck && ack.sequencia == leitura.sequencia &&
        ack.adc == leitura.adc && ack.umidade == leitura.umidade) {
      ultimoAck = agora;
      aguardaAck = false;
      enlace = true;
      Serial.printf("ACK #%lu recebido do gateway\n", (unsigned long)ack.sequencia);
    }
  }
  if (agora - ultimoAck >= PERDA_MS) enlace = false;
  digitalWrite(PIN_LED, !enlace || (agora / 500) % 2);
  if (agora - ultimoEnvio >= INTERVALO_MS) {
    ultimoEnvio = agora;
    enviarLeitura();
  }
  delay(1);
}
