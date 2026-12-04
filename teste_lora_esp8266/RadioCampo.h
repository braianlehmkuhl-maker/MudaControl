#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <LoRa.h>

// Copia identica nos dois sketches para que cada pasta abra sozinha na IDE.
// ESP8266 e ESP32 classico usam a mesma ordem de bytes (little-endian).
struct __attribute__((packed)) Quadro {
  uint8_t assinatura[2];
  uint8_t versao;
  char tipo;                 // 'D' = leitura, 'A' = confirmacao da mesma leitura
  uint32_t sequencia;
  uint16_t adc;
  uint8_t umidade;           // 0..100 ou 255 quando ainda nao ha calibracao
};
static_assert(sizeof(Quadro) == 11, "Formato do protocolo divergente");

inline bool iniciarRadio(int nss, int rst, int dio0, long frequencia) {
  LoRa.setPins(nss, rst, dio0);
  LoRa.setSPIFrequency(1000000);
  if (!LoRa.begin(frequencia)) return false;
  LoRa.setSpreadingFactor(7);
  LoRa.setSignalBandwidth(125000);
  LoRa.setCodingRate4(5);
  LoRa.setSyncWord(0x12);
  LoRa.setTxPower(5);
  LoRa.enableCrc();
  LoRa.receive();
  return true;
}

inline uint8_t lerFlagsRadio(int nss) {
  SPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
  digitalWrite(nss, LOW);
  SPI.transfer(0x12);  // SX127x RegIrqFlags
  const uint8_t flags = SPI.transfer(0);
  digitalWrite(nss, HIGH);
  SPI.endTransaction();
  return flags;
}

inline bool pacoteDisponivel(int nss) {
  const uint8_t flags = lerFlagsRadio(nss);
  return flags != 0xFF && (flags & 0x40);  // RxDone
}

inline bool transmitir(const Quadro& quadro, int nss) {
  if (!LoRa.beginPacket()) return false;
  LoRa.write(reinterpret_cast<const uint8_t*>(&quadro), sizeof(quadro));
  LoRa.endPacket(true);
  const uint32_t inicio = millis();
  bool concluido = false;
  while (!concluido && uint32_t(millis() - inicio) < 500) {
    delay(1);
    const uint8_t flags = lerFlagsRadio(nss);
    concluido = flags != 0xFF && (flags & 0x08);   // TxDone
  }
  LoRa.idle();
  LoRa.receive();
  return concluido;
}

// Chamar somente apos RxDone para manter a recepcao continua entre pacotes.
inline bool lerQuadro(Quadro& quadro, char tipo) {
  const int tamanho = LoRa.parsePacket();   // tambem verifica o CRC
  bool lido = tamanho == sizeof(quadro);
  if (lido) {
    lido = LoRa.readBytes(reinterpret_cast<uint8_t*>(&quadro), sizeof(quadro)) == sizeof(quadro);
  }
  LoRa.receive();
  return lido && quadro.assinatura[0] == 'M' && quadro.assinatura[1] == 'C' &&
         quadro.versao == 1 && quadro.tipo == tipo && quadro.adc <= 1023 &&
         (quadro.umidade <= 100 || quadro.umidade == 255);
}
