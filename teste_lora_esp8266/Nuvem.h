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
};

void iniciarNuvem();
void atualizarNuvem(const LeituraRadio& leitura);
