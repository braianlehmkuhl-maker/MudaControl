#include "Nuvem.h"
#include "RadioCampo.h"
#include <esp_timer.h>

#if !defined(ARDUINO_ARCH_ESP32) || !defined(CONFIG_IDF_TARGET_ESP32)
#error "Selecione ESP32 Dev Module (ESP32 classico)."
#endif

constexpr int PIN_NSS = 27, PIN_RESET = 14, PIN_DIO0 = 26, PIN_LED = 25;
constexpr long FREQUENCIA_HZ = 433000000L;
int64_t ultimaRecepcao = -PERDA_MS;
int64_t ultimoAviso = 0;

void setup() {
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, HIGH);
  Serial.begin(115200);
  Serial.println(F("\nMudaControl ESP32 | gateway de campo"));
  iniciarNuvem();
  Serial.println(F("LoRa: iniciando SPI (SCK 18, MISO 19, MOSI 23, NSS 27, RST 14)."));
  SPI.begin(18, 19, 23, PIN_NSS);
  while (!iniciarRadio(PIN_NSS, PIN_RESET, PIN_DIO0, FREQUENCIA_HZ)) {
    Serial.println(F("Falha ao iniciar LoRa. Verifique SPI e alimentacao."));
    delay(5000);
  }
  Serial.println(F("Gateway aguardando leitura do campo."));
}

void loop() {
  const int64_t agora = esp_timer_get_time() / 1000;
  if (pacoteDisponivel(PIN_NSS)) {
    const int rssi = LoRa.packetRssi();
    const float snr = LoRa.packetSnr();
    Quadro quadro;
    if (lerQuadro(quadro, 'D')) {
      ultimaRecepcao = agora;
      atualizarNuvem({agora, quadro.sequencia, quadro.adc, quadro.umidade, rssi, snr});
      quadro.tipo = 'A';
      delay(20);  // Tempo para o transmissor voltar ao modo de recepcao.
      const bool respondeu = transmitir(quadro, PIN_NSS);
      Serial.printf("RX #%lu  ADC=%u  RSSI=%d dBm  SNR=%.2f dB  ACK=%s\n",
                    (unsigned long)quadro.sequencia, quadro.adc, rssi, snr,
                    respondeu ? "enviado" : "falhou");
    }
  }
  const bool semEnlace = agora - ultimaRecepcao >= PERDA_MS;
  if (semEnlace && agora - ultimoAviso >= 15000) {
    ultimoAviso = agora;
    Serial.printf("LoRa: sem leitura valida do ESP8266 em %ld MHz.\n", FREQUENCIA_HZ / 1000000);
  }
  digitalWrite(PIN_LED, semEnlace || (agora / 500) % 2);
  delay(2);
}
