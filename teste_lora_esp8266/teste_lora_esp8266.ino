#include <SPI.h>
#include <LoRa.h>

#if defined(ARDUINO_ARCH_ESP8266)
constexpr char PLACA[] = "ESP8266";
constexpr uint8_t PIN_NSS = 15;   // D8
constexpr uint8_t PIN_RESET = 4;  // D2
constexpr uint8_t PIN_DIO0 = 5;   // D1
#elif defined(ARDUINO_ARCH_ESP32) && defined(CONFIG_IDF_TARGET_ESP32) && CONFIG_IDF_TARGET_ESP32
constexpr char PLACA[] = "ESP32 classico";
constexpr uint8_t PIN_NSS = 27;
constexpr uint8_t PIN_RESET = 14;
constexpr uint8_t PIN_DIO0 = 26;
#else
#error "Selecione uma NodeMCU/D1 mini ESP8266 ou um ESP32 Dev Module classico."
#endif

constexpr uint32_t SPI_HZ = 1000000;
constexpr long FREQUENCIA_HZ = 433000000L;  // Confirme a banda do módulo.
constexpr uint8_t REG_IRQ_FLAGS = 0x12;
constexpr uint8_t IRQ_TX_DONE = 0x08;
constexpr uint8_t IRQ_RX_DONE = 0x40;

uint8_t lerRegistro(uint8_t endereco) {
  SPI.beginTransaction(SPISettings(SPI_HZ, MSBFIRST, SPI_MODE0));
  digitalWrite(PIN_NSS, LOW);
  SPI.transfer(endereco & 0x7F);
  uint8_t valor = SPI.transfer(0);
  digitalWrite(PIN_NSS, HIGH);
  SPI.endTransaction();
  return valor;
}

void pararTeste() {
  while (true) {
    delay(100);
  }
}

void conferirModo(const char* etapa, uint8_t esperado) {
  // Compara o bit LoRa e os três bits de modo. O bit de banda pode variar.
  constexpr uint8_t mascara = 0x87;
  unsigned long inicio = millis();
  uint8_t lido;
  do {
    delay(1);
    lido = lerRegistro(0x01);
    if ((lido & mascara) == esperado) break;
  } while (millis() - inicio < 100);

  Serial.printf("%s: RegOpMode=0x%02X, com mascara=0x%02X, esperado=0x%02X\n",
                etapa, lido, lido & mascara, esperado);
  if ((lido & mascara) != esperado) {
    Serial.printf("Falha em %s. RegVersion agora=0x%02X\n",
                  etapa, lerRegistro(0x42));
    pararTeste();
  }
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println(F("\nIniciando teste LoRa"));
  Serial.printf("Placa: %s | NSS=%u RESET=%u DIO0=%u\n",
                PLACA, PIN_NSS, PIN_RESET, PIN_DIO0);
#if defined(ARDUINO_ARCH_ESP32)
  SPI.begin(18, 19, 23, PIN_NSS);  // SCK, MISO, MOSI, NSS do DevKit clássico
#endif
  LoRa.setPins(PIN_NSS, PIN_RESET, PIN_DIO0);
  LoRa.setSPIFrequency(SPI_HZ);
  if (!LoRa.begin(FREQUENCIA_HZ)) {
    Serial.print(F("Falha SPI. RegVersion = 0x"));
    Serial.println(lerRegistro(0x42), HEX);
    pararTeste();
  }

  Serial.printf("RegVersion=0x%02X, RegOpMode inicial=0x%02X\n",
                lerRegistro(0x42), lerRegistro(0x01));
  LoRa.sleep();
  conferirModo("Sono", 0x80);
  LoRa.idle();
  conferirModo("Espera", 0x81);

  LoRa.setSpreadingFactor(7);
  LoRa.setSignalBandwidth(125000L);
  LoRa.setCodingRate4(5);
  LoRa.setSyncWord(0x12);
  LoRa.enableCrc();
  LoRa.setTxPower(5);  // dBm, para o teste de bancada.

  LoRa.receive();
  conferirModo("Recepcao", 0x85);
  Serial.println(F("Teste local OK: SPI e modo de recepcao."));
  Serial.println(F("Envie t pelo Monitor Serial para transmitir um pacote."));
}

void enviarTeste() {
  static unsigned long sequencia = 0;
  if (!LoRa.beginPacket()) {
    Serial.println(F("Radio ocupado. Tente novamente."));
    return;
  }
  char mensagem[48];
  snprintf(mensagem, sizeof(mensagem), "%s teste %lu", PLACA, ++sequencia);
  LoRa.print(mensagem);
  LoRa.endPacket(true);

  // Aguarda a conclusão local da transmissão, inclusive se o outro nó estiver desligado.
  unsigned long inicio = millis();
  bool concluido = false;
  while (!concluido && millis() - inicio < 1000) {
    delay(1);
    uint8_t flags = lerRegistro(REG_IRQ_FLAGS);
    concluido = flags != 0xFF && (flags & IRQ_TX_DONE) != 0;
  }
  LoRa.idle();
  LoRa.receive();
  if (concluido) {
    Serial.printf("TX: %s\n", mensagem);
  } else {
    Serial.println(F("Tempo de transmissao esgotado. Confira a alimentacao do radio."));
  }
}

void lerPacote() {
  // Mantém a recepção contínua até o rádio sinalizar um pacote.
  if ((lerRegistro(REG_IRQ_FLAGS) & IRQ_RX_DONE) == 0) return;
  int tamanho = LoRa.parsePacket();
  if (tamanho > 0) {
    char texto[256];
    size_t usados = 0;
    Serial.print(F("Pacote de "));
    Serial.print(tamanho);
    Serial.print(F(" bytes | RSSI "));
    Serial.print(LoRa.packetRssi());
    Serial.print(F(" dBm | dados (hex):"));
    while (LoRa.available()) {
      uint8_t valor = LoRa.read();
      texto[usados++] = (valor >= 32 && valor <= 126) ? char(valor) : '.';
      Serial.print(' ');
      if (valor < 16) Serial.print('0');
      Serial.print(valor, HEX);
    }
    Serial.println();
    texto[usados] = '\0';
    Serial.printf("RX: %s\n", texto);
  }
  LoRa.receive();
}

void loop() {
  lerPacote();
  if (Serial.available()) {
    int comando = Serial.read();
    if (comando == 't' || comando == 'T') enviarTeste();
  }
  delay(1);
}
