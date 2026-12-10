#pragma once
#include <Arduino.h>

constexpr int64_t PERDA_MS = 35000;
struct LeituraRadio {
  int64_t recebidaMs;
  uint32_t sequencia;
  uint16_t adc;
  uint8_t umidade;
  int rssi;
  float snr;
  int16_t temperatura;   // decimos de grau C; INT16_MIN quando o DHT11 nao respondeu
  uint8_t umidadeAr;     // 0..100 ou 255
};

void iniciarNuvem();
void atualizarNuvem(const LeituraRadio& leitura);
