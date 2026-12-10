/*
  MudaControl - Diagnostico do radio LoRa (SX1276/77/78, ex.: Ra-02)

  Copia identica em diagnostico_lora/, gateway_esp32/ e teste_lora_esp8266/,
  para que cada pasta abra sozinha na IDE. Altere uma e copie para as outras.

  Nao usa a biblioteca LoRa: fala direto com os registradores do SX127x para
  testar cada pino separadamente. Tudo fica no namespace diag para nao colidir
  com os nomes dos sketches de producao.

  Uso: diag::entrarModoDiagnostico(sairReinicia). Ele roda o diagnostico local
  (pinos, SPI, RST, oscilador, TX, DIO0, ruido) e depois fica no modo de teste
  de sinal: HELLO a cada ~3 s com o diagnostico desta placa e, quando ouve a
  outra placa (tambem em modo diagnostico), teste de ida e volta automatico.
  Comandos: 'd' repete o diagnostico, 's' repete o teste de sinal e, se
  sairReinicia for true, 'q' reinicia a placa e volta ao programa normal.

  No ESP8266 o 3V3 so e medido se o sketch definir DIAG_MEDIR_VCC e chamar
  ADC_MODE(ADC_VCC); isso desliga o A0, entao a producao nao usa.
*/
#pragma once
#include <Arduino.h>
#include <SPI.h>

#if defined(ARDUINO_ARCH_ESP8266)
#define DIAG_ESP8266 1
#elif defined(ARDUINO_ARCH_ESP32)
#if !defined(CONFIG_IDF_TARGET_ESP32)
#error "Selecione ESP32 Dev Module (ESP32 classico). C3/S2/S3 tem outra pinagem."
#endif
#define DIAG_ESP32 1
#include <esp_system.h>
#else
#error "Selecione uma placa ESP8266 (NodeMCU / D1 mini) ou ESP32 Dev Module."
#endif

#if defined(DIAG_ESP8266) && defined(DIAG_MEDIR_VCC)
#define DIAG_VCC 1
#endif

namespace diag {

// ----------------------------- Configuracao -----------------------------
#ifdef DIAG_ESP8266
constexpr char PLACA[] = "ESP8266";
constexpr int PIN_SCK = 14, PIN_MISO = 12, PIN_MOSI = 13, PIN_NSS = 15, PIN_RST = 4, PIN_DIO0 = 5;
#else
constexpr char PLACA[] = "ESP32";
constexpr int PIN_SCK = 18, PIN_MISO = 19, PIN_MOSI = 23, PIN_NSS = 27, PIN_RST = 14, PIN_DIO0 = 26;
#endif

constexpr long FREQUENCIA_HZ = 433000000L;  // igual a producao
constexpr int SF = 9;                       // igual a LORA_SF do RadioCampo.h
constexpr int POTENCIA_DBM = 17;            // igual a LORA_POTENCIA_DBM do RadioCampo.h (2..17, PA_BOOST)
constexpr float LIMITE_SNR = -2.5f * (SF - 4);  // menor SNR que o SX127x ainda demodula (SF9: -12,5 dB)
constexpr uint32_t ESPERA_RESPOSTA_MS = 1500;   // ping + resposta em SF9 levam ~450 ms no ar
constexpr uint32_t HELLO_MS = 3000;         // intervalo base dos HELLO no modo continuo
constexpr int PINGS_TESTE = 20;             // pings do teste de sinal
constexpr uint32_t PAR_PERDIDO_MS = 20000;  // sem HELLO da outra placa por este tempo = sinal perdido

// ------------------------- Registradores SX127x -------------------------
enum : uint8_t {
  REG_FIFO = 0x00, REG_OP_MODE = 0x01, REG_FRF_MSB = 0x06, REG_FRF_MID = 0x07, REG_FRF_LSB = 0x08,
  REG_PA_CONFIG = 0x09, REG_OCP = 0x0B, REG_LNA = 0x0C, REG_FIFO_ADDR_PTR = 0x0D,
  REG_FIFO_TX_BASE = 0x0E, REG_FIFO_RX_BASE = 0x0F, REG_FIFO_RX_CURRENT = 0x10,
  REG_IRQ_FLAGS = 0x12, REG_RX_NB_BYTES = 0x13, REG_PKT_SNR = 0x19, REG_PKT_RSSI = 0x1A,
  REG_RSSI = 0x1B, REG_MODEM_CONFIG_1 = 0x1D, REG_MODEM_CONFIG_2 = 0x1E,
  REG_PREAMBLE_MSB = 0x20, REG_PREAMBLE_LSB = 0x21, REG_PAYLOAD_LENGTH = 0x22,
  REG_MODEM_CONFIG_3 = 0x26, REG_SYNC_WORD = 0x39, REG_DIO_MAPPING_1 = 0x40,
  REG_VERSION = 0x42, REG_PA_DAC = 0x4D
};
enum : uint8_t { MODO_SLEEP = 0x80, MODO_STDBY = 0x81, MODO_TX = 0x83, MODO_RX_CONT = 0x85 };
constexpr uint8_t IRQ_TX_DONE = 0x08, IRQ_CRC_ERR = 0x20, IRQ_RX_DONE = 0x40;
constexpr uint8_t VERSAO_SX127X = 0x12;
constexpr uint8_t MODEM_CONFIG_1 = 0x72;  // BW 125 kHz, CR 4/5, cabecalho explicito
constexpr uint8_t MODEM_CONFIG_2 = (SF << 4) | 0x04;  // SF, CRC ligado
constexpr uint32_t FRF = (uint32_t)(((uint64_t)FREQUENCIA_HZ << 19) / 32000000ULL);

// Registradores lidos logo apos o reset e seus valores de fabrica.
const uint8_t REGS_ID[4] = {REG_VERSION, REG_OP_MODE, REG_FRF_MSB, REG_FRF_MID};
const uint8_t PADRAO_ID[4] = {0x12, 0x09, 0x6C, 0x80};

// ------------------------------- Tipos -------------------------------
enum Estado : uint8_t { EST_NT, EST_OK, EST_AVISO, EST_FALHA };
enum Item : uint8_t {
  IT_PLACA, IT_PINOS, IT_SPI, IT_RST, IT_INTEGRIDADE, IT_SPI_HW, IT_MODOS, IT_TX, IT_DIO0, IT_RUIDO, N_ITENS
};
const char* const NOME_ITEM[N_ITENS] = {
  "Placa e alimentacao", "Curto nos pinos", "Comunicacao SPI", "Pino RST", "Integridade SPI",
  "SPI por hardware", "Modos / oscilador", "Transmissao (PA)", "Pino DIO0", "Ruido em RX"
};
const char* const ROTULO[] = {"nao testado", "OK", "AVISO", "FALHA"};

struct Sinal {
  const char* nome;
  int pino;
};
// Pinos que da para testar contra curto. DIO0 e saida do modulo; no ESP8266 o
// NSS (GPIO15) tem pull-down na propria placa, entao fica de fora.
const Sinal TESTAVEIS[] = {
  {"SCK", PIN_SCK}, {"MOSI", PIN_MOSI}, {"MISO", PIN_MISO}, {"RST", PIN_RST},
#ifdef DIAG_ESP32
  {"NSS", PIN_NSS},
#endif
};
constexpr int N_TESTAVEIS = sizeof(TESTAVEIS) / sizeof(TESTAVEIS[0]);

struct ResultadoTx {
  bool txDone = false, dio0Antes = false, dio0Subiu = false, dio0Desceu = false;
  uint32_t us = 0;
  uint8_t modoFinal = 0;
  int vccAntes = -1, vccDurante = -1;
};

struct Pacote {
  bool crcErrado = false;
  uint8_t n = 0, m = 0;  // tamanho recebido / bytes guardados em dados
  char dados[65] = {};
  int rssi = 0;
  float snr = 0;
};

// Um sentido do enlace (quem transmite -> quem recebe).
struct Direcao {
  int enviados = 0, recebidos = 0;
  int rssi = 0;    // medido no receptor
  float snr = 0;
};

// A outra placa, conhecida pelos HELLO que ela envia.
struct Par {
  bool visto = false;
  uint32_t id = 0, ultimoSeq = 0, ultimoVisto = 0;
  char placa[10] = {};
  char estados[N_ITENS + 1] = {};  // diagnostico dela: '-' nao testado, 'O' OK, 'A' aviso, 'F' falha
  int rssi = 0;                    // como esta placa ouve a outra
  float snr = 0;
  bool meOuve = false;             // como a outra ouve esta placa
  int rssiDeMim = 0;
  float snrDeMim = 0;
};

// ------------------------------- Estado -------------------------------
Estado estadoItem[N_ITENS];
String detalheItem[N_ITENS];
bool usarSpiHw = false;
uint32_t spiHwHz = 1000000;
uint16_t meioPeriodoUs = 2;
bool radioPronto = false;
bool sairReiniciaPlaca = false;  // 'q' reinicia a placa (modo diagnostico dentro da producao)
uint32_t meuId = 0;
uint32_t proximoHello = 0, ultimoStatus = 0;
uint32_t seqHello = 0, hellosOk = 0, recebidos = 0, errosCrc = 0;
Par par;
bool testeAgendado = false;
uint32_t testeEm = 0, pausaHelloAte = 0;
uint32_t ultimoResultado = 0;  // id do ultimo teste cujo resultado ja foi impresso
uint32_t respTesteId = 0;      // teste em que esta placa responde aos pings
int respContagem = 0;
long respSomaRssi = 0;
float respSomaSnr = 0;


// ------------------------------ Utilitarios ------------------------------
String hx(uint8_t v) {
  char b[5];
  snprintf(b, sizeof(b), "0x%02X", v);
  return String(b);
}

String gpio(int p) {
  String s = String("GPIO") + p;
#ifdef DIAG_ESP8266
  static const int8_t D[] = {16, 5, 4, 0, 2, 14, 12, 13, 15};
  for (int i = 0; i < 9; ++i) {
    if (D[i] == p) {
      s += String(" (D") + i + ")";
      break;
    }
  }
#endif
  return s;
}

String sinal(const char* nome, int p) {
  return String(nome) + " " + gpio(p);
}

void titulo(int n, const char* texto) {
  Serial.printf("\n[%d/9] %s\n", n, texto);
}

void registrar(uint8_t item, Estado e, const String& msg) {
  static const char* const TAG[] = {"[--]   ", "[OK]   ", "[AVISO]", "[FALHA]"};
  Serial.printf("  %s %s\n", TAG[e], msg.c_str());
  if (e > estadoItem[item]) {
    estadoItem[item] = e;
    detalheItem[item] = msg;
  } else if (e == estadoItem[item] && e >= EST_AVISO) {
    detalheItem[item] += " | " + msg;
  }
}

uint32_t aleatorio(uint32_t max) {
#ifdef DIAG_ESP32
  return esp_random() % max;
#else
  return ESP.random() % max;
#endif
}

// Identificador de 24 bits da placa (parte unica do MAC), para as duas se distinguirem.
uint32_t lerIdPlaca() {
#ifdef DIAG_ESP32
  return (uint32_t)(ESP.getEfuseMac() >> 24) & 0xFFFFFF;
#else
  return ESP.getChipId() & 0xFFFFFF;
#endif
}

char letraEstado(Estado e) {
  return "-OAF"[e];
}

Estado estadoDeLetra(char c) {
  switch (c) {
    case 'O': return EST_OK;
    case 'A': return EST_AVISO;
    case 'F': return EST_FALHA;
    default: return EST_NT;
  }
}

// Separa "A|B|C" no proprio buffer. Devolve o numero de campos.
int dividir(char* s, char** campos, int max) {
  int n = 0;
  campos[n++] = s;
  for (char* p = s; *p && n < max; ++p) {
    if (*p == '|') {
      *p = 0;
      campos[n++] = p + 1;
    }
  }
  return n;
}

// ------------------------------ Acesso SPI ------------------------------
// SPI por software (bit-bang, modo 0): controla cada pino individualmente.
uint8_t bbByte(uint8_t saida) {
  uint8_t entrada = 0;
  for (int8_t bit = 7; bit >= 0; --bit) {
    digitalWrite(PIN_MOSI, (saida >> bit) & 1);
    delayMicroseconds(meioPeriodoUs);
    digitalWrite(PIN_SCK, HIGH);
    entrada = (entrada << 1) | (digitalRead(PIN_MISO) ? 1 : 0);
    delayMicroseconds(meioPeriodoUs);
    digitalWrite(PIN_SCK, LOW);
  }
  return entrada;
}

uint8_t transferir(uint8_t endereco, uint8_t valor) {
  uint8_t r;
  if (usarSpiHw) {
    SPI.beginTransaction(SPISettings(spiHwHz, MSBFIRST, SPI_MODE0));
    digitalWrite(PIN_NSS, LOW);
    SPI.transfer(endereco);
    r = SPI.transfer(valor);
    digitalWrite(PIN_NSS, HIGH);
    SPI.endTransaction();
  } else {
    digitalWrite(PIN_NSS, LOW);
    delayMicroseconds(meioPeriodoUs);
    bbByte(endereco);
    r = bbByte(valor);
    digitalWrite(PIN_NSS, HIGH);
    delayMicroseconds(meioPeriodoUs);
  }
  return r;
}

uint8_t lerReg(uint8_t reg) {
  return transferir(reg & 0x7F, 0x00);
}

void escreverReg(uint8_t reg, uint8_t valor) {
  transferir(reg | 0x80, valor);
}

void modoBitBang(uint8_t modoMiso) {
  if (usarSpiHw) {
    SPI.end();
    usarSpiHw = false;
  }
  pinMode(PIN_NSS, OUTPUT);
  digitalWrite(PIN_NSS, HIGH);
  pinMode(PIN_SCK, OUTPUT);
  digitalWrite(PIN_SCK, LOW);
  pinMode(PIN_MOSI, OUTPUT);
  digitalWrite(PIN_MOSI, LOW);
  pinMode(PIN_MISO, modoMiso);
}

void pinosSeguros() {
  if (usarSpiHw) {
    SPI.end();
    usarSpiHw = false;
  }
  pinMode(PIN_NSS, OUTPUT);
  digitalWrite(PIN_NSS, HIGH);  // modulo desmarcado: MISO fica em alta impedancia
  pinMode(PIN_SCK, INPUT);
  pinMode(PIN_MOSI, INPUT);
  pinMode(PIN_MISO, INPUT);
  pinMode(PIN_RST, INPUT_PULLUP);
  pinMode(PIN_DIO0, INPUT);
}

void pulsoReset() {
  pinMode(PIN_RST, OUTPUT);
  digitalWrite(PIN_RST, LOW);
  delay(2);
  digitalWrite(PIN_RST, HIGH);
  delay(10);
}

uint8_t esperarModo(uint8_t alvo, uint32_t timeoutMs) {
  const uint32_t inicio = millis();
  uint8_t m;
  do {
    m = lerReg(REG_OP_MODE);
    if ((m & 0x87) == (alvo & 0x87)) break;
    delay(1);
  } while (millis() - inicio < timeoutMs);
  return m;
}

void configurarLoRa() {
  escreverReg(REG_OP_MODE, 0x00);        // sleep FSK: o bit LoRa so muda em sleep
  delay(2);
  escreverReg(REG_OP_MODE, MODO_SLEEP);  // sleep LoRa
  delay(2);
  escreverReg(REG_FRF_MSB, (FRF >> 16) & 0xFF);
  escreverReg(REG_FRF_MID, (FRF >> 8) & 0xFF);
  escreverReg(REG_FRF_LSB, FRF & 0xFF);
  escreverReg(REG_FIFO_TX_BASE, 0x00);
  escreverReg(REG_FIFO_RX_BASE, 0x00);
  escreverReg(REG_LNA, lerReg(REG_LNA) | 0x03);
  escreverReg(REG_MODEM_CONFIG_3, 0x04);  // AGC automatico
  escreverReg(REG_PA_CONFIG, 0x80 | (POTENCIA_DBM - 2));
  escreverReg(REG_OCP, 0x2B);             // limite de 100 mA, como a biblioteca LoRa
  escreverReg(REG_PA_DAC, 0x84);
  escreverReg(REG_MODEM_CONFIG_1, MODEM_CONFIG_1);
  escreverReg(REG_MODEM_CONFIG_2, MODEM_CONFIG_2);
  escreverReg(REG_PREAMBLE_MSB, 0x00);
  escreverReg(REG_PREAMBLE_LSB, 0x08);
  escreverReg(REG_SYNC_WORD, 0x12);
  escreverReg(REG_DIO_MAPPING_1, 0x00);
}

float tempoNoArMs(uint8_t n) {
  const int sf = SF, cr = 1, crc = 1;
  const float tsym = (float)(1 << sf) / 125000.0f * 1000.0f;
  const int num = 8 * n - 4 * sf + 28 + 16 * crc;
  const int den = 4 * sf;
  const int blocos = num > 0 ? (num + den - 1) / den : 0;
  return (8 + 4.25f + 8 + blocos * (cr + 4)) * tsym;
}

ResultadoTx transmitirPacote(const uint8_t* dados, uint8_t n) {
  ResultadoTx r;
  escreverReg(REG_OP_MODE, MODO_STDBY);
  esperarModo(MODO_STDBY, 20);
  escreverReg(REG_DIO_MAPPING_1, 0x40);  // DIO0 = TxDone
  escreverReg(REG_IRQ_FLAGS, 0xFF);
  escreverReg(REG_FIFO_TX_BASE, 0x00);
  escreverReg(REG_FIFO_ADDR_PTR, 0x00);
  for (uint8_t i = 0; i < n; ++i) escreverReg(REG_FIFO, dados[i]);
  escreverReg(REG_PAYLOAD_LENGTH, n);
  delayMicroseconds(100);
  r.dio0Antes = digitalRead(PIN_DIO0);
#ifdef DIAG_VCC
  r.vccAntes = ESP.getVcc();
#endif
  const uint32_t t0 = micros();
  escreverReg(REG_OP_MODE, MODO_TX);
  while (micros() - t0 < 2000000UL) {
    if (!r.dio0Subiu && digitalRead(PIN_DIO0)) r.dio0Subiu = true;
    const uint8_t irq = lerReg(REG_IRQ_FLAGS);
    if (irq != 0xFF && (irq & IRQ_TX_DONE)) {
      r.us = micros() - t0;
      r.txDone = true;
      break;
    }
#ifdef DIAG_VCC
    if (r.vccDurante < 0 && micros() - t0 > 10000UL) r.vccDurante = ESP.getVcc();
#endif
    yield();
  }
  if (r.txDone && !r.dio0Subiu) {
    delayMicroseconds(50);
    r.dio0Subiu = digitalRead(PIN_DIO0);
  }
  r.modoFinal = lerReg(REG_OP_MODE);
  escreverReg(REG_IRQ_FLAGS, 0xFF);
  delayMicroseconds(100);
  r.dio0Desceu = !digitalRead(PIN_DIO0);
  escreverReg(REG_OP_MODE, MODO_STDBY);
  return r;
}

void entrarRecepcao() {
  escreverReg(REG_DIO_MAPPING_1, 0x00);  // DIO0 = RxDone
  escreverReg(REG_IRQ_FLAGS, 0xFF);
  escreverReg(REG_OP_MODE, MODO_RX_CONT);
}

bool enviarTexto(const char* txt) {
  const ResultadoTx r = transmitirPacote((const uint8_t*)txt, strlen(txt));
  entrarRecepcao();
  return r.txDone;
}

bool pacoteDisponivel(Pacote& p) {
  const uint8_t irq = lerReg(REG_IRQ_FLAGS);
  if (irq == 0xFF || !(irq & IRQ_RX_DONE)) return false;
  p.crcErrado = irq & IRQ_CRC_ERR;
  p.n = lerReg(REG_RX_NB_BYTES);
  escreverReg(REG_FIFO_ADDR_PTR, lerReg(REG_FIFO_RX_CURRENT));
  p.m = p.n < 64 ? p.n : 64;
  for (uint8_t i = 0; i < p.m; ++i) p.dados[i] = lerReg(REG_FIFO);
  p.dados[p.m] = 0;
  p.snr = (int8_t)lerReg(REG_PKT_SNR) / 4.0f;
  p.rssi = -164 + lerReg(REG_PKT_RSSI);  // porta LF (433 MHz)
  if (p.snr < 0) p.rssi += (int)p.snr;    // correcao do datasheet abaixo do ruido
  escreverReg(REG_IRQ_FLAGS, 0xFF);
  return true;
}

bool ehDiag(const Pacote& p) {
  return !p.crcErrado && p.m >= 9 && memcmp(p.dados, "MCDIAG|", 7) == 0;
}

// ------------------------------ Etapas ------------------------------
void testarPlaca() {
  titulo(1, "Placa e alimentacao");
  Serial.printf("  Placa: %s id %06lX | %ld Hz, SF%d, BW125k, CR4/5, sync 0x12, %d dBm\n", PLACA,
                (unsigned long)meuId, FREQUENCIA_HZ, SF, POTENCIA_DBM);
  Serial.printf("  Pinos: %s | %s | %s\n", sinal("SCK", PIN_SCK).c_str(), sinal("MISO", PIN_MISO).c_str(),
                sinal("MOSI", PIN_MOSI).c_str());
  Serial.printf("         %s | %s | %s\n", sinal("NSS", PIN_NSS).c_str(), sinal("RST", PIN_RST).c_str(),
                sinal("DIO0", PIN_DIO0).c_str());
#ifdef DIAG_ESP32
  const char* motivo;
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: motivo = "energia ligada"; break;
    case ESP_RST_EXT: motivo = "pino EN"; break;
    case ESP_RST_SW: motivo = "software / gravacao"; break;
    case ESP_RST_PANIC: motivo = "erro (panic)"; break;
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT: motivo = "watchdog"; break;
    case ESP_RST_DEEPSLEEP: motivo = "deep sleep"; break;
    case ESP_RST_BROWNOUT: motivo = "BROWNOUT (queda de tensao)"; break;
    default: motivo = "outro"; break;
  }
  if (esp_reset_reason() == ESP_RST_BROWNOUT) {
    registrar(IT_PLACA, EST_AVISO,
              "O ESP32 reiniciou por BROWNOUT (queda de tensao): fonte ou cabo USB fraco, "
              "ou consumo alto no 3V3. O radio usa o mesmo 3V3.");
  } else {
    registrar(IT_PLACA, EST_OK,
              String("Ultimo reset: ") + motivo + ". O ESP32 nao mede o proprio 3V3; "
              "se precisar, meca com multimetro no VCC do modulo.");
  }
#else
  Serial.printf("  Ultimo reset: %s\n", ESP.getResetReason().c_str());
#ifdef DIAG_VCC
  const int vcc = ESP.getVcc();
  if (vcc < 3000) {
    registrar(IT_PLACA, EST_AVISO,
              String("3V3 baixo: ") + vcc + " mV (esperado ~3300). Fonte/cabo USB fraco ou regulador sobrecarregado.");
  } else {
    registrar(IT_PLACA, EST_OK, String("3V3 da placa = ") + vcc + " mV.");
  }
#else
  registrar(IT_PLACA, EST_OK,
            "3V3 nao medido aqui (o A0 fica com o sensor). Para medir, use o sketch diagnostico_lora "
            "ou um multimetro no VCC do modulo.");
#endif
#endif
}

void testarPinos() {
  titulo(2, "Curto-circuito nos pinos (antes de falar com o radio)");
  bool emCurtoGnd[N_TESTAVEIS] = {};
  bool algum = false;
  for (int i = 0; i < N_TESTAVEIS; ++i) {
    const Sinal& t = TESTAVEIS[i];
    pinosSeguros();
    pinMode(t.pino, INPUT_PULLUP);
    delay(2);
    if (digitalRead(t.pino) == LOW) {
      registrar(IT_PINOS, EST_FALHA,
                sinal(t.nome, t.pino) + " fica em LOW mesmo com pull-up: curto com GND "
                "(fio descascado encostando, ponte de solda, parafuso ou carcaca).");
      emCurtoGnd[i] = true;
      algum = true;
    }
#ifdef DIAG_ESP32
    if (t.pino != PIN_RST) {  // o NRESET do modulo pode ter pull-up interno
      pinosSeguros();
      pinMode(t.pino, INPUT_PULLDOWN);
      delay(2);
      if (digitalRead(t.pino) == HIGH) {
        registrar(IT_PINOS, EST_AVISO,
                  sinal(t.nome, t.pino) + " fica em HIGH mesmo com pull-down: curto com 3V3 "
                  "(ou resistor de pull-up no modulo).");
        algum = true;
      }
    }
#endif
  }
  bool reportado[N_TESTAVEIS][N_TESTAVEIS] = {};
  for (int a = 0; a < N_TESTAVEIS; ++a) {
    for (int b = 0; b < N_TESTAVEIS; ++b) {
      if (a == b || emCurtoGnd[a] || emCurtoGnd[b]) continue;
      // NSS em LOW seleciona o modulo e ele passa a dirigir o MISO: nao e curto.
      if (TESTAVEIS[a].pino == PIN_NSS && TESTAVEIS[b].pino == PIN_MISO) continue;
      const int lo = min(a, b), hi = max(a, b);
      if (reportado[lo][hi]) continue;
      pinosSeguros();
      pinMode(TESTAVEIS[a].pino, OUTPUT);
      digitalWrite(TESTAVEIS[a].pino, LOW);
      pinMode(TESTAVEIS[b].pino, INPUT_PULLUP);
      delay(1);
      if (digitalRead(TESTAVEIS[b].pino) == LOW) {
        reportado[lo][hi] = true;
        algum = true;
        registrar(IT_PINOS, EST_FALHA,
                  String("Curto entre ") + sinal(TESTAVEIS[a].nome, TESTAVEIS[a].pino) + " e " +
                  sinal(TESTAVEIS[b].nome, TESTAVEIS[b].pino) + " (ponte de solda ou fios encostados).");
      }
    }
  }
  pinosSeguros();
  if (!algum) {
#ifdef DIAG_ESP32
    registrar(IT_PINOS, EST_OK, "Nenhum curto com GND/3V3 nem entre SCK, MOSI, MISO, RST e NSS.");
#else
    registrar(IT_PINOS, EST_OK, "Nenhum curto com GND nem entre SCK, MOSI, MISO e RST.");
#endif
  }
}

void lerConjunto(uint8_t* v) {
  for (int i = 0; i < 4; ++i) v[i] = lerReg(REGS_ID[i]);
}

bool todosIguais(const uint8_t* v, uint8_t x) {
  for (int i = 0; i < 4; ++i)
    if (v[i] != x) return false;
  return true;
}

String listar(const uint8_t* v) {
  String s;
  for (int i = 0; i < 4; ++i) s += hx(REGS_ID[i]) + "=" + hx(v[i]) + " ";
  return s;
}

bool testarSpi() {
  titulo(3, "Comunicacao SPI com o modulo (SPI por software, lento)");
  meioPeriodoUs = 2;
  pulsoReset();
  uint8_t up[4], dn[4];
  modoBitBang(INPUT_PULLUP);
  lerConjunto(up);
#ifdef DIAG_ESP32
  modoBitBang(INPUT_PULLDOWN);
  lerConjunto(dn);
#else
  memcpy(dn, up, sizeof(up));
#endif
  modoBitBang(INPUT);
  Serial.printf("  Esperado apos reset:     %s\n", listar(PADRAO_ID).c_str());
  Serial.printf("  Lido (MISO c/ pull-up):  %s\n", listar(up).c_str());
#ifdef DIAG_ESP32
  Serial.printf("  Lido (MISO c/ pull-down):%s\n", listar(dn).c_str());
#endif

  if (up[0] == VERSAO_SX127X && dn[0] == VERSAO_SX127X) {
    registrar(IT_SPI, EST_OK, "Modulo SX1276/77/78 identificado (RegVersion = 0x12).");
    return true;
  }

#ifdef DIAG_ESP32
  const bool semResposta = todosIguais(up, 0xFF) && todosIguais(dn, 0x00);
#else
  const bool semResposta = todosIguais(up, 0xFF);
#endif
  if (semResposta) {
    registrar(IT_SPI, EST_FALHA,
              String("Nenhum chip responde: o MISO (") + gpio(PIN_MISO) +
              ") so segue o pull-up/pull-down interno. Causas, da mais comum: "
              "(1) modulo sem alimentacao: meca 3,3 V entre VCC e GND do proprio modulo; "
              "(2) GND do modulo nao ligado ao GND da placa; "
              "(3) fio MISO solto, no GPIO errado, ou MISO/MOSI trocados; "
              "(4) fio NSS (" + gpio(PIN_NSS) + ") solto: sem NSS em LOW o modulo nao responde.");
    return false;
  }

  bool constante = true;
  for (int i = 1; i < 4; ++i)
    if (up[i] != up[0] || dn[i] != up[0]) constante = false;
  if (constante) {
    registrar(IT_SPI, EST_FALHA,
              String("O modulo devolve sempre ") + hx(up[0]) +
              " para qualquer registrador: o MISO responde, mas os comandos nao chegam. "
              "Confira " + sinal("SCK", PIN_SCK) + " e " + sinal("MOSI", PIN_MOSI) +
              ": fio solto, GPIO errado ou SCK/MOSI trocados.");
    return false;
  }

  // Tenta de novo bem devagar para separar mau contato de ligacao errada.
  meioPeriodoUs = 50;
  pulsoReset();
  const uint8_t lento = lerReg(REG_VERSION);
  if (lento == VERSAO_SX127X) {
    registrar(IT_SPI, EST_FALHA,
              String("So funciona com SPI muito lento (rapido leu ") + hx(up[0]) +
              ", devagar leu 0x12): mau contato, fios longos ou GND comum fraco em SCK/MOSI/MISO. "
              "A producao usa 1 MHz e vai falhar assim. Os testes seguintes continuam devagar.");
    return true;
  }
  meioPeriodoUs = 2;
  if (up[0] == 0x22 || lento == 0x22) {
    registrar(IT_SPI, EST_FALHA,
              "O chip e um SX1272 (versao 0x22), nao SX1276/77/78. A biblioteca e a frequencia "
              "de 433 MHz da producao exigem SX1276/77/78 (ex.: Ra-02).");
    return false;
  }
  registrar(IT_SPI, EST_FALHA,
            String("Respostas inconsistentes (") + listar(up) +
            "). Confira SCK, MOSI e MISO (mau contato, fios trocados) e o GND comum entre placa e modulo.");
  return false;
}

void testarRst() {
  titulo(4, "Pino RST");
  escreverReg(REG_FRF_MSB, 0x55);
  const uint8_t gravado = lerReg(REG_FRF_MSB);
  if (gravado != 0x55) {
    registrar(IT_RST, EST_AVISO,
              String("Nao deu para testar: a gravacao de teste voltou ") + hx(gravado) + " (veja Integridade SPI).");
    return;
  }
  pulsoReset();
  const uint8_t depois = lerReg(REG_FRF_MSB);
  if (depois == 0x6C) {
    registrar(IT_RST, EST_OK, String("Pulso em ") + sinal("RST", PIN_RST) + " reinicia o modulo.");
  } else if (depois == 0x55) {
    escreverReg(REG_FRF_MSB, 0x6C);
    registrar(IT_RST, EST_FALHA,
              String("Pulso em ") + sinal("RST", PIN_RST) +
              " nao reinicia o modulo: fio RST solto, no GPIO errado ou no pino errado do modulo. "
              "Sem RST o radio pode ficar travado ate desligar a energia.");
  } else {
    registrar(IT_RST, EST_AVISO,
              String("Depois do reset o registrador leu ") + hx(depois) + " (esperado 0x6C).");
  }
}

void testarIntegridade() {
  titulo(5, "Integridade do SPI (gravacao/leitura e estabilidade)");
  const uint8_t regs[] = {REG_FRF_MSB, REG_FRF_MID, REG_FRF_LSB};
  const uint8_t padroes[] = {0x55, 0xAA, 0x00, 0xFF, 0x0F, 0xF0};
  int falhas = 0;
  uint8_t bitsErrados = 0;
  for (uint8_t r : regs) {
    for (uint8_t p : padroes) {
      escreverReg(r, p);
      const uint8_t v = lerReg(r);
      if (v != p) {
        ++falhas;
        bitsErrados |= v ^ p;
      }
    }
  }
  escreverReg(REG_FRF_MSB, 0x6C);
  escreverReg(REG_FRF_MID, 0x80);
  escreverReg(REG_FRF_LSB, 0x00);
  if (falhas) {
    registrar(IT_INTEGRIDADE, EST_FALHA,
              String(falhas) + " de 18 gravacoes voltaram diferentes (bits com erro: " + hx(bitsErrados) +
              "). Bit preso ou ruido em MOSI/MISO.");
  } else {
    registrar(IT_INTEGRIDADE, EST_OK, "18 gravacoes e leituras conferidas.");
  }
  int erros = 0;
  for (int i = 0; i < 500; ++i) {
    if (lerReg(REG_VERSION) != VERSAO_SX127X) ++erros;
    if (i % 50 == 0) yield();
  }
  if (erros == 0) {
    registrar(IT_INTEGRIDADE, EST_OK, "500 leituras seguidas sem erro.");
  } else {
    registrar(IT_INTEGRIDADE, erros < 25 ? EST_AVISO : EST_FALHA,
              String(erros) + " de 500 leituras erradas: mau contato intermitente. Aperte ou ressolde os "
              "jumpers (o problema pode aparecer so com a caixa fechada ou os fios dobrados).");
  }
}

bool testarSpiHw() {
  titulo(6, "SPI por hardware (o mesmo caminho dos sketches de producao)");
#ifdef DIAG_ESP8266
  if (PIN_SCK != 14 || PIN_MISO != 12 || PIN_MOSI != 13) {
    registrar(IT_SPI_HW, EST_FALHA,
              "No ESP8266 o SPI por hardware so funciona em SCK=GPIO14 (D5), MISO=GPIO12 (D6), MOSI=GPIO13 (D7).");
    return false;
  }
  SPI.begin();
#else
  SPI.begin(PIN_SCK, PIN_MISO, PIN_MOSI, -1);
#endif
  pinMode(PIN_NSS, OUTPUT);
  digitalWrite(PIN_NSS, HIGH);
  usarSpiHw = true;
  const uint32_t freqs[] = {1000000, 4000000, 8000000};
  int erros[3];
  for (int k = 0; k < 3; ++k) {
    spiHwHz = freqs[k];
    erros[k] = 0;
    for (int i = 0; i < 200; ++i)
      if (lerReg(REG_VERSION) != VERSAO_SX127X) ++erros[k];
    Serial.printf("  %lu MHz: %d de 200 leituras erradas\n", (unsigned long)(freqs[k] / 1000000), erros[k]);
    yield();
  }
  spiHwHz = 1000000;
  if (erros[0] > 0) {
    registrar(IT_SPI_HW, EST_FALHA,
              String("SPI por hardware falha a 1 MHz (") + erros[0] +
              "/200 erros), a frequencia da producao, embora funcione por software. "
              "Fios longos, mau contato ou GND comum fraco: encurte e reforce os fios SPI.");
    modoBitBang(INPUT);
    return false;
  }
  if (erros[1] || erros[2]) {
    registrar(IT_SPI_HW, EST_AVISO,
              "OK a 1 MHz (producao), mas com erros a 4/8 MHz: pouca margem; fios longos ou mau contato.");
  } else {
    registrar(IT_SPI_HW, EST_OK, "Sem erros a 1, 4 e 8 MHz.");
  }
  return true;
}

bool testarModos() {
  titulo(7, "Modos de operacao e oscilador do modulo");
  configurarLoRa();
  uint8_t m = lerReg(REG_OP_MODE);
  if ((m & 0x87) != MODO_SLEEP) {
    registrar(IT_MODOS, EST_FALHA,
              String("Nao entrou em LoRa sleep (RegOpMode = ") + hx(m) + ", esperado 0x80).");
    return false;
  }
  const uint8_t conf[][2] = {
    {REG_FRF_MSB, (uint8_t)(FRF >> 16)}, {REG_FRF_MID, (uint8_t)(FRF >> 8)}, {REG_FRF_LSB, (uint8_t)FRF},
    {REG_MODEM_CONFIG_1, MODEM_CONFIG_1}, {REG_MODEM_CONFIG_2, MODEM_CONFIG_2}, {REG_SYNC_WORD, 0x12},
    {REG_PA_CONFIG, (uint8_t)(0x80 | (POTENCIA_DBM - 2))}
  };
  int divergentes = 0;
  for (const auto& c : conf) {
    const uint8_t v = lerReg(c[0]);
    if (v != c[1]) {
      ++divergentes;
      Serial.printf("  registrador %s: gravado %s, lido %s\n", hx(c[0]).c_str(), hx(c[1]).c_str(), hx(v).c_str());
    }
  }
  if (divergentes) {
    registrar(IT_MODOS, EST_FALHA,
              String(divergentes) + " registradores de configuracao nao ficaram gravados: escrita SPI instavel.");
    return false;
  }
  escreverReg(REG_OP_MODE, MODO_STDBY);
  m = esperarModo(MODO_STDBY, 50);
  if ((m & 0x87) != MODO_STDBY) {
    if ((m & 0x87) == MODO_SLEEP) {
      registrar(IT_MODOS, EST_FALHA,
                "O modulo nao sai do SLEEP (RegOpMode fica em 0x80): o oscilador (cristal 32 MHz) do modulo "
                "nao parte ou o 3V3 no modulo esta instavel. Meca 3,3 V no VCC do modulo; se estiver ok, "
                "o modulo provavelmente esta danificado (troque o modulo). E o mesmo sintoma do log do gateway (modo=0x80).");
    } else {
      registrar(IT_MODOS, EST_FALHA,
                String("Standby nao confirmado (RegOpMode = ") + hx(m) + ", esperado 0x81).");
    }
    return false;
  }
  registrar(IT_MODOS, EST_OK, "Sleep -> standby OK (oscilador do modulo funcionando).");
  escreverReg(REG_OP_MODE, MODO_RX_CONT);
  m = esperarModo(MODO_RX_CONT, 50);
  if ((m & 0x87) != MODO_RX_CONT) {
    registrar(IT_MODOS, EST_FALHA,
              String("Nao entra em recepcao continua (RegOpMode = ") + hx(m) +
              ", esperado 0x85). Oscilador/PLL do modulo ou 3V3 instavel; troque o modulo se o 3V3 estiver ok.");
    return false;
  }
  registrar(IT_MODOS, EST_OK, "Standby -> recepcao continua OK.");
  escreverReg(REG_OP_MODE, MODO_STDBY);
  return true;
}

bool testarTx() {
  titulo(8, "Transmissao e pino DIO0");
  char buf[32];
  const uint8_t n = (uint8_t)snprintf(buf, sizeof(buf), "MCDIAG|X|%s|teste", PLACA);  // 'X' e ignorado
  const ResultadoTx r = transmitirPacote((const uint8_t*)buf, n);
  const float esperado = tempoNoArMs(n);
#ifdef DIAG_VCC
  Serial.printf("  3V3 antes do TX: %d mV | durante o TX: %d mV\n", r.vccAntes, r.vccDurante);
#endif
  if (!r.txDone) {
    const uint8_t m = r.modoFinal;
    if ((m & 0x80) == 0 || lerReg(REG_MODEM_CONFIG_2) != MODEM_CONFIG_2) {
      registrar(IT_TX, EST_FALHA,
                String("O radio reiniciou durante o TX (RegOpMode = ") + hx(m) +
                "): o 3V3 do modulo cai quando o PA liga. Fonte ou cabo fraco, fio 3V3/GND fino ou com mau "
                "contato; ponha um capacitor de 100 uF + 100 nF entre VCC e GND do modulo.");
    } else if ((m & 0x87) == MODO_TX) {
      registrar(IT_TX, EST_FALHA,
                "O radio ficou 2 s em TX sem terminar (TxDone nunca veio): PA, oscilador ou alimentacao do modulo.");
    } else {
      registrar(IT_TX, EST_FALHA,
                String("TxDone nunca chegou (RegOpMode = ") + hx(m) + "). Alimentacao ou modulo danificado.");
    }
    return false;
  }
  const float ms = r.us / 1000.0f;
  const float razao = ms / esperado;
  if (razao < 0.75f || razao > 1.25f) {
    registrar(IT_TX, EST_FALHA,
              String("O TX levou ") + String(ms, 1) + " ms, esperado ~" + String(esperado, 1) +
              " ms: o relogio (cristal 32 MHz) do modulo esta errado e o outro radio nao vai entender. Troque o modulo.");
  } else {
    registrar(IT_TX, EST_OK,
              String("Pacote de ") + n + " bytes transmitido em " + String(ms, 1) + " ms (esperado ~" +
              String(esperado, 1) + " ms): PA e cristal OK.");
  }
  if ((lerReg(REG_OP_MODE) & 0x80) == 0 || lerReg(REG_MODEM_CONFIG_2) != MODEM_CONFIG_2 ||
      lerReg(REG_FRF_MID) != (uint8_t)(FRF >> 8)) {
    registrar(IT_TX, EST_FALHA,
              "A configuracao do radio se perdeu depois do TX: o modulo reiniciou por queda no 3V3. "
              "Reforce alimentacao/GND e ponha 100 uF + 100 nF junto ao modulo.");
  }
#ifdef DIAG_VCC
  if (r.vccAntes > 0 && r.vccDurante > 0 && r.vccAntes - r.vccDurante > 200) {
    registrar(IT_PLACA, EST_AVISO,
              String("O 3V3 caiu ") + (r.vccAntes - r.vccDurante) + " mV durante o TX: alimentacao fraca.");
  }
#endif
  const String d0 = sinal("DIO0", PIN_DIO0);
  if (r.dio0Antes) {
    registrar(IT_DIO0, EST_AVISO, d0 + " ja estava em HIGH antes do TX: curto com 3V3 ou GPIO errado.");
  } else if (!r.dio0Subiu) {
    registrar(IT_DIO0, EST_AVISO,
              String("O radio sinalizou TxDone, mas ") + d0 +
              " nao subiu: fio DIO0 solto ou no GPIO errado. Os sketches de producao leem as IRQs pelo SPI, "
              "entao isto sozinho nao explica a falha do enlace.");
  } else if (!r.dio0Desceu) {
    registrar(IT_DIO0, EST_AVISO, d0 + " continua HIGH depois de limpar a IRQ: curto com 3V3.");
  } else {
    registrar(IT_DIO0, EST_OK, d0 + " sobe no TxDone e desce ao limpar a IRQ.");
  }
  return true;
}

void testarRuido() {
  titulo(9, "Ruido de fundo na frequencia (informativo)");
  escreverReg(REG_DIO_MAPPING_1, 0x00);
  escreverReg(REG_OP_MODE, MODO_RX_CONT);
  esperarModo(MODO_RX_CONT, 50);
  delay(10);
  long soma = 0;
  for (int i = 0; i < 32; ++i) {
    soma += lerReg(REG_RSSI);
    delay(3);
  }
  const int rssi = -164 + (int)(soma / 32);  // porta LF (433 MHz)
  if (rssi > -90) {
    registrar(IT_RUIDO, EST_AVISO,
              String("Ruido alto (") + rssi + " dBm): interferencia perto da antena (fonte chaveada, regulador, "
              "fios do ESP) ou outro transmissor na faixa.");
  } else {
    registrar(IT_RUIDO, EST_OK,
              String("Ruido de fundo ~") + rssi + " dBm (tipico: -125 a -100 dBm). Isto nao mede a antena.");
  }
  escreverReg(REG_OP_MODE, MODO_STDBY);
}

void imprimirResumo() {
  Serial.println(F("\n==================== RESUMO ===================="));
  for (int i = 0; i < N_ITENS; ++i) Serial.printf("  %-22s %s\n", NOME_ITEM[i], ROTULO[estadoItem[i]]);
  int principal = -1;
  for (int i = 0; i < N_ITENS && principal < 0; ++i)
    if (estadoItem[i] == EST_FALHA) principal = i;
  for (int i = 0; i < N_ITENS && principal < 0; ++i)
    if (estadoItem[i] == EST_AVISO) principal = i;
  Serial.println();
  if (principal >= 0) {
    Serial.printf(">> PROBLEMA PROVAVEL (%s):\n   %s\n", NOME_ITEM[principal], detalheItem[principal].c_str());
    bool cabecalho = false;
    for (int i = 0; i < N_ITENS; ++i) {
      if (i == principal || estadoItem[i] < EST_AVISO) continue;
      if (!cabecalho) {
        Serial.println(F(">> Tambem verifique:"));
        cabecalho = true;
      }
      Serial.printf("   - %s: %s\n", NOME_ITEM[i], detalheItem[i].c_str());
    }
    if (estadoItem[IT_SPI] == EST_FALHA) {
      Serial.println(F("   (Os itens 'nao testado' dependem do SPI: corrija este primeiro.)"));
    }
  } else {
    Serial.println(F(">> Nenhum problema encontrado no radio, nos fios e na alimentacao desta placa."));
  }
  Serial.println(F("\n>> ANTENA: o SX127x nao mede a antena sozinho. Este teste confirma radio, fios e"));
  Serial.println(F("   alimentacao desta placa. Para testar antena e enlace, ponha a outra placa tambem em"));
  Serial.println(F("   diagnostico ('d' no Monitor Serial dela): o TESTE DE SINAL roda sozinho. Confira tambem:"));
  Serial.println(F("   - antena ligada no pino/pad ANT do modulo (nao em outro pad) e bem soldada/rosqueada;"));
  Serial.println(F("   - antena e modulo da mesma banda (433 MHz) nas duas pontas;"));
  Serial.println(F("   - caixa metalica bloqueia o sinal: use caixa plastica ou antena para fora da caixa;"));
  Serial.println(F("   - antena longe de fios, bateria e placa; cabo pigtail sem dobra forte ou esmagado."));
  Serial.println(F("================================================="));
  if (radioPronto) {
    Serial.println(F("Modo continuo: HELLO a cada ~3 s levando o diagnostico desta placa; escuta entre eles."));
    Serial.println(F("Quando a outra placa for ouvida, o teste de sinal roda sozinho. Comandos: 's' teste de"));
    Serial.println(F("sinal, 'd' repetir o diagnostico.\n"));
  } else {
    Serial.println(F("Radio indisponivel para o teste de sinal. Corrija o item acima e digite 'd' para repetir."));
  }
  if (sairReiniciaPlaca) {
    Serial.println(F("Digite 'q' para sair do diagnostico e voltar ao programa normal.\n"));
  }
}

void rodarDiagnostico() {
  for (int i = 0; i < N_ITENS; ++i) {
    estadoItem[i] = EST_NT;
    detalheItem[i] = "";
  }
  radioPronto = false;
  par = Par();
  testeAgendado = false;
  respTesteId = ultimoResultado = 0;
  Serial.println(F("\n================================================="));
  Serial.printf("  MudaControl | Diagnostico do radio LoRa | %s\n", PLACA);
  Serial.println(F("================================================="));
  testarPlaca();
  testarPinos();
  if (testarSpi()) {
    testarRst();
    testarIntegridade();
    testarSpiHw();
    if (testarModos()) {
      radioPronto = testarTx();
      testarRuido();
    }
  }
  imprimirResumo();
  if (radioPronto) {
    seqHello = hellosOk = recebidos = errosCrc = 0;
    entrarRecepcao();
    proximoHello = millis() + 500 + aleatorio(1500);
  }
  ultimoStatus = millis();
}

// ------------------------- Teste de sinal (duas placas) -------------------------
// Protocolo em texto, sempre comecando com "MCDIAG|":
//   H|placa|id|seq|estados|rssi|snr10  HELLO com o diagnostico de quem envia e como ele ouve a outra
//   P|idOrigem|teste|k                 ping k do teste
//   R|teste|k|rssi|snr10|contagem      resposta ao ping: como o ping chegou e quantos ja chegaram
//   F|teste                            fim dos pings: pergunta o total recebido
//   G|teste|contagem|rssi|snr10        total de pings recebidos e media de RSSI/SNR
//   T|teste|...                        resultado final, para a outra placa imprimir tambem

String nomeLocal() {
  return String(PLACA) + " (esta)";
}

String nomeRemoto() {
  return String(par.visto || par.placa[0] ? par.placa : "outra") + " (outra)";
}

const char* classificar(float snr) {
  if (snr >= 5) return "excelente";
  if (snr >= 0) return "bom";
  if (snr >= LIMITE_SNR + 5) return "fraco";
  return "critico (perto do limite de SNR do SF)";
}

int perdaPct(const Direcao& d) {
  return d.enviados > 0 ? (100 * (d.enviados - d.recebidos)) / d.enviados : 100;
}

void imprimirDirecao(const String& de, const String& para, const Direcao& d) {
  const String rotulo = de + " -> " + para;
  if (d.recebidos <= 0) {
    Serial.printf("  %-34s nada chegou -> SEM SINAL neste sentido\n", rotulo.c_str());
    return;
  }
  Serial.printf("  %-34s %d de %d (%d%% perda) | RSSI %d dBm | SNR %.1f dB | %s\n", rotulo.c_str(), d.recebidos,
                d.enviados, perdaPct(d), d.rssi, d.snr, classificar(d.snr));
}

void imprimirPinagemDupla() {
  Serial.printf("  %-22s %-14s %-14s\n", "Item", nomeLocal().c_str(), nomeRemoto().c_str());
  for (int i = 0; i < N_ITENS; ++i) {
    const char* remoto = par.estados[0] ? ROTULO[estadoDeLetra(par.estados[i])] : "?";
    Serial.printf("  %-22s %-14s %-14s\n", NOME_ITEM[i], ROTULO[estadoItem[i]], remoto);
  }
}

void imprimirDiagRemoto() {
  Serial.printf("\n[PAR] Outra placa encontrada: %s id %06lX. Diagnostico das duas:\n", par.placa, (unsigned long)par.id);
  imprimirPinagemDupla();
  bool problema = false;
  for (int i = 0; i < N_ITENS; ++i) problema |= estadoDeLetra(par.estados[i]) >= EST_AVISO;
  if (problema) {
    Serial.println(F("  A outra placa tem AVISO/FALHA: o detalhe (qual pino) esta no Monitor Serial dela."));
  }
  Serial.println();
}

// Imprime o resultado do teste do ponto de vista desta placa.
void imprimirVeredito(const Direcao& saida, const Direcao& entrada) {
  const String local = nomeLocal(), remoto = nomeRemoto();
  Serial.println(F("\n================= TESTE DE SINAL ================="));
  Serial.println(F("Pinagem e radio (diagnostico de cada placa):"));
  imprimirPinagemDupla();
  Serial.println(F("\nSinal (20 pings de ida e volta):"));
  imprimirDirecao(local, remoto, saida);
  imprimirDirecao(remoto, local, entrada);
  Serial.println(F("\n>> VEREDITO:"));
  const bool chegaLa = saida.recebidos > 0, chegaAqui = entrada.recebidos > 0;
  if (!chegaLa && !chegaAqui) {
    if (par.visto && !par.meOuve) {
      Serial.printf("   Esta placa ouve os HELLO da %s (RSSI %d dBm), mas ela nao ouve esta placa.\n"
                    "   O sinal desta placa nao chega la: transmissor desta placa (PA, 3V3 caindo no TX)\n"
                    "   ou receptor da outra. A antena vale igual nos dois sentidos, entao nao e so antena.\n",
                    par.placa, par.rssi);
    } else if (par.visto) {
      Serial.println(F("   As placas se ouviram nos HELLO, mas os pings nao passaram: sinal no limite ou"));
      Serial.println(F("   interferencia. Repita com 's' com as placas mais perto."));
    } else {
      Serial.println(F("   Nenhum pacote passou entre as placas. Se o diagnostico das duas deu OK (veja o"));
      Serial.println(F("   Monitor Serial de cada uma), os radios funcionam: o problema esta entre as antenas"));
      Serial.println(F("   (desconectada, fora do pino ANT, banda errada), em caixa metalica, ou a outra placa"));
      Serial.println(F("   nao esta em modo diagnostico ('d' no Monitor Serial dela)."));
    }
  } else if (chegaLa != chegaAqui) {
    const String tx = chegaLa ? remoto : local;
    const String rx = chegaLa ? local : remoto;
    Serial.printf("   So um sentido funciona: o sinal de %s nao chega em %s.\n"
                  "   Suspeite do transmissor de %s (PA, 3V3 caindo no TX) ou do receptor de %s.\n"
                  "   A antena vale igual nos dois sentidos, entao nao e so antena.\n",
                  tx.c_str(), rx.c_str(), tx.c_str(), rx.c_str());
  } else {
    bool problema = false;
    const int pior = min(saida.rssi, entrada.rssi);
    if (pior < -90) {
      problema = true;
      Serial.printf("   Sinal fraco (pior RSSI %d dBm). Com as placas a menos de 2 m o esperado e acima de\n"
                    "   -70 dBm: antena desconectada, fora do pino ANT, de outra banda, ou placa em caixa\n"
                    "   metalica. A antena vale igual nos dois sentidos: para achar qual placa, troque as\n"
                    "   antenas entre elas, ou tire uma placa de cada vez da caixa, e repita com 's'.\n",
                    pior);
    }
    const int diferenca = saida.rssi - entrada.rssi;  // > 0: o sinal desta placa chega mais forte la
    if (abs(diferenca) >= 10) {
      problema = true;
      const String fraco = diferenca < 0 ? local : remoto;
      const String outro = diferenca < 0 ? remoto : local;
      Serial.printf("   Assimetria de %d dB: o sinal que sai de %s chega mais fraco. Suspeite do\n"
                    "   transmissor de %s (PA, 3V3 caindo no TX) ou do receptor de %s.\n",
                    abs(diferenca), fraco.c_str(), fraco.c_str(), outro.c_str());
    }
    const int perda = max(perdaPct(saida), perdaPct(entrada));
    if (perda > 10) {
      problema = true;
      Serial.printf("   Perda de ate %d%% dos pacotes: sinal no limite, interferencia ou mau contato\n"
                    "   intermitente (veja 'Integridade SPI' das duas placas).\n",
                    perda);
    }
    if (!problema) {
      Serial.println(F("   ENLACE OK nos dois sentidos: radios e antenas das duas placas funcionando."));
      Serial.println(F("   Se a producao ainda falha, repita este teste com tudo montado na caixa e na"));
      Serial.println(F("   distancia real ('s' repete o teste)."));
    }
  }
  bool cabecalho = false;
  for (int i = 0; i < N_ITENS; ++i) {
    const Estado l = estadoItem[i], r = par.estados[0] ? estadoDeLetra(par.estados[i]) : EST_NT;
    if (l < EST_AVISO && r < EST_AVISO) continue;
    if (!cabecalho) {
      Serial.println(F(">> PINAGEM / RADIO a corrigir:"));
      cabecalho = true;
    }
    if (l >= EST_AVISO) Serial.printf("   - %s: %s em '%s' -> %s\n", local.c_str(), ROTULO[l], NOME_ITEM[i], detalheItem[i].c_str());
    if (r >= EST_AVISO)
      Serial.printf("   - %s: %s em '%s' (detalhe no Monitor Serial dela)\n", remoto.c_str(), ROTULO[r], NOME_ITEM[i]);
  }
  Serial.println(F("   (Limites de RSSI pensados para teste de bancada, placas a menos de 2 m.)"));
  Serial.println(F("=================================================="));
  Serial.println(F("Comandos: 's' repete o teste de sinal, 'd' repete o diagnostico.\n"));
}

void tratarPing(char** c, int n, const Pacote& p) {
  if (n < 5) return;
  if (strtoul(c[2], nullptr, 16) == meuId) return;
  const uint32_t tid = strtoul(c[3], nullptr, 10);
  if (tid != respTesteId) {
    respTesteId = tid;
    respContagem = 0;
    respSomaRssi = 0;
    respSomaSnr = 0;
    testeAgendado = false;
    Serial.printf("\n[TESTE] %s iniciou o teste de sinal; esta placa responde aos pings...\n", nomeRemoto().c_str());
  }
  ++respContagem;
  respSomaRssi += p.rssi;
  respSomaSnr += p.snr;
  pausaHelloAte = millis() + 5000;
  char txt[64];
  snprintf(txt, sizeof(txt), "MCDIAG|R|%lu|%s|%d|%d|%d", (unsigned long)tid, c[4], p.rssi, (int)lroundf(p.snr * 10),
           respContagem);
  delay(5);
  enviarTexto(txt);
}

void tratarFim(char** c, int n) {
  if (n < 3 || strtoul(c[2], nullptr, 10) != respTesteId || respTesteId == 0) return;
  pausaHelloAte = millis() + 3000;
  const int rssi = respContagem ? (int)(respSomaRssi / respContagem) : 0;
  const float snr = respContagem ? respSomaSnr / respContagem : 0;
  char txt[64];
  snprintf(txt, sizeof(txt), "MCDIAG|G|%lu|%d|%d|%d", (unsigned long)respTesteId, respContagem, rssi,
           (int)lroundf(snr * 10));
  delay(5);
  enviarTexto(txt);
}

void tratarResultado(char** c, int n) {
  if (n < 11) return;
  const uint32_t tid = strtoul(c[2], nullptr, 10);
  if (tid == ultimoResultado) return;  // o resultado e enviado duas vezes
  ultimoResultado = tid;
  // Campos do ponto de vista de quem iniciou: ida = iniciador -> esta placa.
  Direcao entrada, saida;
  entrada.enviados = atoi(c[3]);
  entrada.recebidos = atoi(c[4]);
  saida.enviados = atoi(c[5]);
  saida.recebidos = atoi(c[6]);
  entrada.rssi = atoi(c[7]);
  entrada.snr = atoi(c[8]) / 10.0f;
  saida.rssi = atoi(c[9]);
  saida.snr = atoi(c[10]) / 10.0f;
  pausaHelloAte = millis() + 1000;
  imprimirVeredito(saida, entrada);
}

void tratarHello(char** c, int n, const Pacote& p) {
  if (n < 8) return;
  const uint32_t id = strtoul(c[3], nullptr, 16);
  if (id == meuId) return;
  const uint32_t seq = strtoul(c[4], nullptr, 10);
  const bool novo = !par.visto || par.id != id || seq < par.ultimoSeq || strncmp(par.estados, c[5], N_ITENS) != 0;
  par.visto = true;
  par.id = id;
  par.ultimoSeq = seq;
  par.ultimoVisto = millis();
  strncpy(par.placa, c[2], sizeof(par.placa) - 1);
  strncpy(par.estados, c[5], N_ITENS);
  par.estados[N_ITENS] = 0;
  par.rssi = p.rssi;
  par.snr = p.snr;
  par.meOuve = strcmp(c[6], "na") != 0;
  if (par.meOuve) {
    par.rssiDeMim = atoi(c[6]);
    par.snrDeMim = atoi(c[7]) / 10.0f;
  }
  Serial.printf("[RX] HELLO de %s #%lu: chega aqui com RSSI %d dBm SNR %.1f dB", par.placa, (unsigned long)seq, p.rssi, p.snr);
  if (par.meOuve) {
    Serial.printf(" | ela ouve esta placa com RSSI %d dBm SNR %.1f dB\n", par.rssiDeMim, par.snrDeMim);
  } else {
    Serial.println(F(" | ela ainda nao ouviu esta placa"));
  }
  if (novo) {
    imprimirDiagRemoto();
    // So a placa de menor id inicia, para as duas nao comecarem juntas.
    if (meuId < id) {
      testeAgendado = true;
      testeEm = millis() + 2000;
      Serial.println(F("[TESTE] Teste de sinal automatico em 2 s."));
    } else {
      Serial.println(F("[TESTE] A outra placa vai iniciar o teste de sinal (ou digite 's' aqui)."));
    }
  }
}

void tratarPacote(Pacote& p) {
  if (p.crcErrado) {
    ++errosCrc;
    Serial.printf("[RX] Pacote com CRC errado (%u bytes, RSSI %d dBm, SNR %.1f dB): sinal fraco ou interferencia.\n",
                  p.n, p.rssi, p.snr);
    return;
  }
  ++recebidos;
  if (ehDiag(p)) {
    char* c[12];
    const int n = dividir(p.dados, c, 12);
    switch (c[1][0]) {
      case 'H': tratarHello(c, n, p); break;
      case 'P': tratarPing(c, n, p); break;
      case 'F': tratarFim(c, n); break;
      case 'T': tratarResultado(c, n); break;
      default: break;  // R/G atrasados ou pacote 'X' do teste de TX
    }
  } else if (p.n == 11 && p.dados[0] == 'M' && p.dados[1] == 'C') {
    uint32_t seq;
    memcpy(&seq, p.dados + 4, sizeof(seq));
    Serial.printf("[RX] Quadro do MudaControl (tipo %c, seq %lu) RSSI %d dBm SNR %.1f dB: a outra placa roda o "
                  "sketch de producao e o sinal dela chega aqui.\n",
                  p.dados[3], (unsigned long)seq, p.rssi, p.snr);
  } else {
    Serial.printf("[RX] Pacote desconhecido de %u bytes, RSSI %d dBm (outro dispositivo na faixa).\n", p.n, p.rssi);
  }
}

void executarTesteSinal() {
  testeAgendado = false;
  if (!radioPronto) {
    Serial.println(F("[TESTE] O radio desta placa falhou no diagnostico: corrija isso antes do teste de sinal."));
    return;
  }
  const uint32_t tid = 1 + aleatorio(999999);
  Serial.printf("\n[TESTE] Teste de sinal com %s: %d pings de ida e volta.\n", nomeRemoto().c_str(), PINGS_TESTE);
  if (!par.visto) Serial.println(F("  (Nenhuma outra placa ouvida ainda; tentando assim mesmo.)"));
  int pongs = 0, contRemota = 0;
  long somaRssiIda = 0, somaRssiVolta = 0;
  float somaSnrIda = 0, somaSnrVolta = 0;
  char txt[64];
  char* c[12];
  Pacote p;
  for (int k = 1; k <= PINGS_TESTE; ++k) {
    snprintf(txt, sizeof(txt), "MCDIAG|P|%06lX|%lu|%d", (unsigned long)meuId, (unsigned long)tid, k);
    const uint32_t t0 = millis();
    if (!enviarTexto(txt)) {
      Serial.printf("  ping %2d: falha no TX desta placa\n", k);
      continue;
    }
    bool ok = false;
    while (!ok && millis() - t0 < ESPERA_RESPOSTA_MS) {
      if (!pacoteDisponivel(p)) {
        delay(1);
        continue;
      }
      if (p.crcErrado) ++errosCrc;
      if (!ehDiag(p)) continue;
      const int n = dividir(p.dados, c, 12);
      if (c[1][0] == 'P' && n >= 5 && strtoul(c[2], nullptr, 16) < meuId) {
        Serial.println(F("  A outra placa iniciou um teste ao mesmo tempo e tem prioridade: esta placa vai responder."));
        tratarPing(c, n, p);
        return;
      }
      if (c[1][0] != 'R' || n < 7 || strtoul(c[2], nullptr, 10) != tid) continue;
      contRemota = max(contRemota, atoi(c[6]));
      if (atoi(c[3]) != k) continue;  // resposta atrasada de um ping anterior
      ok = true;
      ++pongs;
      const int rIda = atoi(c[4]);
      const float sIda = atoi(c[5]) / 10.0f;
      somaRssiIda += rIda;
      somaSnrIda += sIda;
      somaRssiVolta += p.rssi;
      somaSnrVolta += p.snr;
      Serial.printf("  ping %2d: resposta em %3lu ms | ida RSSI %4d dBm SNR %5.1f dB | volta RSSI %4d dBm SNR %5.1f dB\n",
                    k, (unsigned long)(millis() - t0), rIda, sIda, p.rssi, p.snr);
    }
    if (!ok) Serial.printf("  ping %2d: sem resposta\n", k);
    delay(50);
  }

  // Pergunta quantos pings chegaram la (as respostas podem ter se perdido na volta).
  Direcao ida, volta;  // ida = esta placa -> outra
  ida.enviados = PINGS_TESTE;
  bool temTotal = false;
  for (int tentativa = 0; tentativa < 3 && !temTotal; ++tentativa) {
    snprintf(txt, sizeof(txt), "MCDIAG|F|%lu", (unsigned long)tid);
    const uint32_t t0 = millis();
    enviarTexto(txt);
    while (!temTotal && millis() - t0 < ESPERA_RESPOSTA_MS) {
      if (!pacoteDisponivel(p)) {
        delay(1);
        continue;
      }
      if (!ehDiag(p)) continue;
      const int n = dividir(p.dados, c, 12);
      if (c[1][0] == 'G' && n >= 6 && strtoul(c[2], nullptr, 10) == tid) {
        temTotal = true;
        contRemota = atoi(c[3]);
        ida.rssi = atoi(c[4]);
        ida.snr = atoi(c[5]) / 10.0f;
      }
    }
  }
  ida.recebidos = contRemota;
  if (!temTotal && pongs) {
    ida.rssi = somaRssiIda / pongs;
    ida.snr = somaSnrIda / pongs;
  }
  volta.enviados = contRemota;  // a outra placa responde a cada ping que recebe
  volta.recebidos = pongs;
  if (pongs) {
    volta.rssi = somaRssiVolta / pongs;
    volta.snr = somaSnrVolta / pongs;
  }
  if (ida.recebidos > 0) {
    snprintf(txt, sizeof(txt), "MCDIAG|T|%lu|%d|%d|%d|%d|%d|%d|%d|%d", (unsigned long)tid, ida.enviados,
             ida.recebidos, volta.enviados, volta.recebidos, ida.rssi, (int)lroundf(ida.snr * 10), volta.rssi,
             (int)lroundf(volta.snr * 10));
    for (int i = 0; i < 2; ++i) {
      enviarTexto(txt);
      delay(150);
    }
  }
  ultimoResultado = tid;
  imprimirVeredito(ida, volta);
  pausaHelloAte = millis() + 1000;
}

// --------------------------- Modo continuo ---------------------------
void enviarHello() {
  char estados[N_ITENS + 1];
  for (int i = 0; i < N_ITENS; ++i) estados[i] = letraEstado(estadoItem[i]);
  estados[N_ITENS] = 0;
  char txt[72];
  ++seqHello;
  if (par.visto) {
    snprintf(txt, sizeof(txt), "MCDIAG|H|%s|%06lX|%lu|%s|%d|%d", PLACA, (unsigned long)meuId, (unsigned long)seqHello,
             estados, par.rssi, (int)lroundf(par.snr * 10));
  } else {
    snprintf(txt, sizeof(txt), "MCDIAG|H|%s|%06lX|%lu|%s|na|na", PLACA, (unsigned long)meuId, (unsigned long)seqHello,
             estados);
  }
  if (enviarTexto(txt)) {
    ++hellosOk;
  } else {
    Serial.printf("[TX] HELLO #%lu FALHOU: o radio desta placa nao concluiu o envio. Repita o diagnostico com 'd'.\n",
                  (unsigned long)seqHello);
  }
}


// Um passo do modo continuo: comandos do Monitor Serial, recepcao, HELLO e status.
void passoContinuo() {
  while (Serial.available()) {
    const char c = Serial.read();
    if (c == 'd' || c == 'D') {
      rodarDiagnostico();
      return;
    }
    if (c == 's' || c == 'S') {
      executarTesteSinal();
      return;
    }
    if (sairReiniciaPlaca && (c == 'q' || c == 'Q')) {
      Serial.println(F("\n[DIAG] Saindo do diagnostico: reiniciando a placa no programa normal...\n"));
      Serial.flush();
      delay(100);
      ESP.restart();
    }
  }
  if (!radioPronto) {
    if (millis() - ultimoStatus >= 15000) {
      ultimoStatus = millis();
      Serial.println(sairReiniciaPlaca
                         ? F("[ESPERA] Radio com problema (veja o RESUMO). Corrija e digite 'd' para repetir ou 'q' para sair.")
                         : F("[ESPERA] Radio com problema (veja o RESUMO). Corrija e pressione RESET ou digite 'd'."));
    }
    delay(10);
    return;
  }
  Pacote p;
  if (pacoteDisponivel(p)) tratarPacote(p);
  const uint32_t agora = millis();

  if (testeAgendado && (int32_t)(agora - testeEm) >= 0) {
    executarTesteSinal();
    return;
  }
  if (par.visto && agora - par.ultimoVisto > PAR_PERDIDO_MS) {
    par.visto = false;
    Serial.printf("[PAR] Sem HELLO de %s ha %lu s: sinal perdido (desligada, antena solta ou fora de alcance).\n",
                  par.placa, (unsigned long)(PAR_PERDIDO_MS / 1000));
  }
  // Respondi a um teste, mas o resultado final nao voltou.
  if (respTesteId && respTesteId != ultimoResultado && (int32_t)(agora - pausaHelloAte) >= 0) {
    ultimoResultado = respTesteId;
    Serial.printf("[TESTE] Esta placa recebeu %d pings da outra (RSSI medio %ld dBm, SNR %.1f dB), mas o resultado\n"
                  "        final nao chegou: o sinal desta placa provavelmente nao chega la (transmissor desta\n"
                  "        placa ou receptor da outra). Veja o Monitor Serial da outra placa.\n",
                  respContagem, respContagem ? respSomaRssi / respContagem : 0L,
                  respContagem ? respSomaSnr / respContagem : 0.0f);
  }
  if ((int32_t)(agora - proximoHello) >= 0 && (int32_t)(agora - pausaHelloAte) >= 0) {
    enviarHello();
    proximoHello = millis() + HELLO_MS + aleatorio(1500);
  }
  if (agora - ultimoStatus >= 30000) {
    ultimoStatus = agora;
    Serial.printf("[STATUS] HELLO enviados: %lu | pacotes recebidos: %lu | CRC errado: %lu\n",
                  (unsigned long)hellosOk, (unsigned long)recebidos, (unsigned long)errosCrc);
    if (!par.visto) {
      Serial.println(F("  Nenhuma outra placa ouvida. Na outra placa, digite 'd' no Monitor Serial dela (ou grave o"));
      Serial.println(F("  sketch diagnostico_lora). Se ela ja esta no diagnostico com o radio OK, o problema esta"));
      Serial.println(F("  entre as antenas: antena solta ou fora do pino ANT, banda errada, caixa metalica ou distancia."));
    }
  }
  delay(2);
}

// Roda o diagnostico e fica no modo de teste de sinal. So volta ao programa
// normal reiniciando a placa ('q' quando sairReinicia = true).
[[noreturn]] void entrarModoDiagnostico(bool sairReinicia) {
  sairReiniciaPlaca = sairReinicia;
  // A producao ja iniciou o SPI pela biblioteca LoRa: libera os pinos para os testes.
  SPI.end();
  usarSpiHw = false;
  meuId = lerIdPlaca();
  pinMode(PIN_DIO0, INPUT);
  if (sairReinicia) {
    Serial.println(F("\n[DIAG] Modo diagnostico do radio. O programa normal fica parado; digite 'q' para voltar."));
  }
  rodarDiagnostico();
  for (;;) {
    passoContinuo();
    yield();
  }
}

// Para os sketches de producao: chame no loop() e nas esperas do setup().
// Se chegou 'd' ou 'D' no Monitor Serial, entra no modo diagnostico.
void verificarComandoSerial() {
  while (Serial.available()) {
    const char c = Serial.read();
    if (c == 'd' || c == 'D') entrarModoDiagnostico(true);
  }
}

}  // namespace diag
