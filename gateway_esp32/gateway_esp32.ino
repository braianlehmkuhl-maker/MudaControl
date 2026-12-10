// Grave com Ferramentas > Partition Scheme > "Huge APP (3MB No OTA/1MB SPIFFS)": Wi-Fi + HTTPS
// ocupam ~92% do esquema padrao; com Huge APP o gateway fica em ~38%.
#include "Nuvem.h"
#include "RadioCampo.h"
#include "DiagnosticoLoRa.h"
#include <esp_timer.h>

#if !defined(ARDUINO_ARCH_ESP32) || !defined(CONFIG_IDF_TARGET_ESP32)
#error "Selecione ESP32 Dev Module (ESP32 classico)."
#endif

constexpr int PIN_NSS = 27, PIN_RESET = 14, PIN_DIO0 = 26, PIN_LED = 25;
constexpr long FREQUENCIA_HZ = 433000000L;
constexpr uint32_t MEIO_PERIODO_LED_MS = 500;
int64_t ultimaRecepcao = -PERDA_MS;
int64_t ultimoAviso = 0;

void setup() {
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, HIGH);
  Serial.begin(115200);
  Serial.println(F("\nMudaControl ESP32 | gateway de campo"));
  Serial.println(F("Digite 'd' no Monitor Serial para o diagnostico do radio LoRa."));
  iniciarNuvem();
  Serial.println(F("LoRa: iniciando SPI (SCK 18, MISO 19, MOSI 23, NSS 27, RST 14)."));
  SPI.begin(18, 19, 23, PIN_NSS);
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
  Serial.println(F("Gateway aguardando leitura do campo."));
}

void loop() {
  diag::verificarComandoSerial();  // 'd' entra no diagnostico; 'q' la dentro reinicia a placa
  const int64_t agora = esp_timer_get_time() / 1000;
  const uint8_t flags = lerRegistroRadio(PIN_NSS, 0x12);
  if (flags != 0xFF && (flags & 0x40)) {
    const int rssi = LoRa.packetRssi();
    const float snr = LoRa.packetSnr();
    Quadro quadro;
    if (lerQuadro(quadro, 'D', flags)) {
      ultimaRecepcao = agora;
      atualizarNuvem({agora, quadro.sequencia, quadro.adc, quadro.umidade, rssi, snr, quadro.temperatura, quadro.umidadeAr});
      quadro.tipo = 'A';
      delay(20);  // Tempo para o transmissor voltar ao modo de recepcao.
      const bool respondeu = transmitir(quadro, PIN_NSS);
      Serial.printf("RX #%lu  ADC=%u", (unsigned long)quadro.sequencia, quadro.adc);
      if (quadro.temperatura != SEM_TEMPERATURA) Serial.printf("  T=%.1f C  UR_ar=%u%%", quadro.temperatura / 10.0f, quadro.umidadeAr);
      else Serial.print(F("  T=sem DHT11"));
      Serial.printf("  RSSI=%d dBm  SNR=%.2f dB  ACK=%s\n", rssi, snr, respondeu ? "enviado" : "falhou");
    }
  }
  const bool semEnlace = agora - ultimaRecepcao >= PERDA_MS;
  if (semEnlace && agora - ultimoAviso >= 15000) {
    ultimoAviso = agora;
    Serial.printf("LoRa: sem leitura valida do ESP8266 em %ld MHz.\n", FREQUENCIA_HZ / 1000000);
    logEstadoRadio("RX_SEM_LEITURA", PIN_NSS);
  }
  digitalWrite(PIN_LED, !semEnlace || (agora / MEIO_PERIODO_LED_MS) % 2 == 0);
  delay(2);
}
