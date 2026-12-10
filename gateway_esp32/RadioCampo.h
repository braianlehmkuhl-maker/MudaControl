#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <LoRa.h>

// Copia identica nos dois sketches para que cada pasta abra sozinha na IDE.
// ESP8266 e ESP32 classico usam a mesma ordem de bytes (little-endian).
// Versao 2 acrescenta o DHT11: as duas placas precisam ser gravadas com esta versao.
constexpr uint8_t PROTOCOLO_VERSAO = 2;
constexpr int16_t SEM_TEMPERATURA = INT16_MIN;  // DHT11 ausente ou sem resposta

struct __attribute__((packed)) Quadro {
  uint8_t assinatura[2];
  uint8_t versao;
  char tipo;                 // 'D' = leitura, 'A' = confirmacao da mesma leitura
  uint32_t sequencia;
  uint16_t adc;
  uint8_t umidade;           // 0..100 ou 255 quando ainda nao ha calibracao
  int16_t temperatura;       // decimos de grau C (235 = 23,5 C) ou SEM_TEMPERATURA
  uint8_t umidadeAr;         // umidade relativa do ar do DHT11, 0..100 ou 255
};
static_assert(sizeof(Quadro) == 14, "Formato do protocolo divergente");

#if defined(ARDUINO_ARCH_ESP8266)
constexpr char PLACA_LORA[] = "ESP8266";
#else
constexpr char PLACA_LORA[] = "ESP32";
#endif

inline uint8_t lerRegistroRadio(int nss, uint8_t endereco) {
  digitalWrite(nss, LOW);
  SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
  SPI.transfer(endereco);
  const uint8_t valor = SPI.transfer(0);
  SPI.endTransaction();
  digitalWrite(nss, HIGH);
  return valor;
}

inline void logEstadoRadio(const char* evento, int nss) {
  const uint8_t versao = lerRegistroRadio(nss, 0x42);
  const uint8_t modo = lerRegistroRadio(nss, 0x01);
  const uint8_t irq = lerRegistroRadio(nss, 0x12);
  Serial.printf("[LOG][%s][%lu ms] %s versao=0x%02X modo=0x%02X irq=0x%02X\n",
                PLACA_LORA, millis(), evento, versao, modo, irq);
}

// Configuracao de alcance. As duas placas (e o DiagnosticoLoRa.h) precisam usar os mesmos valores.
// SF9: ~6 dB mais sensivel que SF7; um quadro de 14 bytes leva ~165 ms no ar (cabe no limite de 500 ms do TX).
// 17 dBm: maximo do PA_BOOST sem o modo de 20 dBm. Confira o limite de potencia da Anatel para 433 MHz.
constexpr int LORA_SF = 9;
constexpr int LORA_POTENCIA_DBM = 17;

inline bool iniciarRadio(int nss, int rst, int dio0, long frequencia) {
  LoRa.setPins(nss, rst, dio0);
  LoRa.setSPIFrequency(1000000);
  if (!LoRa.begin(frequencia)) {
    logEstadoRadio("INIT_SPI", nss);
    return false;
  }
  LoRa.setSpreadingFactor(LORA_SF);
  LoRa.setSignalBandwidth(125000);
  LoRa.setCodingRate4(5);
  LoRa.setSyncWord(0x12);
  LoRa.setTxPower(LORA_POTENCIA_DBM);
  LoRa.enableCrc();
  LoRa.receive();
  // A transicao para recepcao pode terminar depois da escrita em RegOpMode.
  const uint32_t inicio = millis();
  uint8_t modo;
  do {
    delay(1);
    modo = lerRegistroRadio(nss, 0x01);
    if ((modo & 0x87) == 0x85) break;
  } while (millis() - inicio < 100);
  if ((modo & 0x87) != 0x85) {
    Serial.printf("[LOG][%s][%lu ms] INIT_MODO_RX modo_observado=0x%02X esperado_mascarado=0x85\n",
                  PLACA_LORA, millis(), modo);
  }
  Serial.printf("[INFO][%s] LoRa configurado: %ld Hz SF%d BW125k CR4/5 %d dBm sync=0x12 CRC ligado, NSS=%d RST=%d DIO0=%d\n",
                PLACA_LORA, frequencia, LORA_SF, LORA_POTENCIA_DBM, nss, rst, dio0);
  return true;
}

inline void logFalhaTx(const char* evento, int nss, const Quadro& quadro) {
  Serial.printf("[LOG][%s] TX tipo=%c seq=%lu\n", PLACA_LORA, quadro.tipo, (unsigned long)quadro.sequencia);
  logEstadoRadio(evento, nss);
}

inline bool transmitir(const Quadro& quadro, int nss) {
  if (!LoRa.beginPacket()) {
    logFalhaTx("TX_OCUPADO", nss, quadro);
    return false;
  }
  if (LoRa.write(reinterpret_cast<const uint8_t*>(&quadro), sizeof(quadro)) != sizeof(quadro)) {
    logFalhaTx("TX_FIFO", nss, quadro);
    LoRa.receive();
    return false;
  }
  LoRa.endPacket(true);
  const uint32_t inicio = millis();
  bool concluido = false;
  while (!concluido && uint32_t(millis() - inicio) < 500) {
    delay(1);
    const uint8_t flags = lerRegistroRadio(nss, 0x12);
    concluido = flags != 0xFF && (flags & 0x08);   // TxDone
  }
  if (!concluido) logFalhaTx("TX_SEM_TXDONE_500MS", nss, quadro);
  LoRa.idle();
  LoRa.receive();
  return concluido;
}

// Recebe as IRQs observadas antes de parsePacket(), que limpa o bit de erro de CRC.
inline bool lerQuadro(Quadro& quadro, char tipo, uint8_t flags) {
  const int tamanho = LoRa.parsePacket();
  const char* erro = nullptr;
  if (flags & 0x20) erro = "RX_CRC";
  else if (tamanho != sizeof(quadro)) erro = "RX_TAMANHO";
  else if (LoRa.readBytes(reinterpret_cast<uint8_t*>(&quadro), sizeof(quadro)) != sizeof(quadro)) erro = "RX_INCOMPLETO";
  else if (quadro.assinatura[0] != 'M' || quadro.assinatura[1] != 'C' || quadro.versao != PROTOCOLO_VERSAO) erro = "RX_PROTOCOLO";
  else if (quadro.tipo != tipo) erro = "RX_TIPO";
  else if (quadro.adc > 1023 || (quadro.umidade > 100 && quadro.umidade != 255) ||
           (quadro.temperatura != SEM_TEMPERATURA && (quadro.temperatura < -400 || quadro.temperatura > 800)) ||
           (quadro.umidadeAr > 100 && quadro.umidadeAr != 255)) erro = "RX_DADOS";
  LoRa.receive();
  if (!erro) return true;
  // Um fluxo de pacotes alheios nao deve saturar a serial.
  static uint32_t ultimoLog = 0;
  static bool jaRegistrou = false;
  const uint32_t agora = millis();
  if (!jaRegistrou || agora - ultimoLog >= 1000) {
    Serial.printf("[LOG][%s][%lu ms] %s esperado=%c bytes_parse=%d irq_rx=0x%02X\n",
                  PLACA_LORA, (unsigned long)agora, erro, tipo, tamanho, flags);
    ultimoLog = agora;
    jaRegistrou = true;
  }
  return false;
}
