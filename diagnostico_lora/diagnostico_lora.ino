/*
  MudaControl - Diagnostico do radio LoRa (SX1276/77/78, ex.: Ra-02)

  Sketch so de diagnostico: funciona sozinho, em uma placa so (ESP32 classico
  ou ESP8266), com apenas o modulo LoRa ligado. Toda a logica esta em
  DiagnosticoLoRa.h, a mesma copia usada pelos sketches de producao (la o
  diagnostico abre digitando 'd' no Monitor Serial).

  Como usar:
    1. Selecione a placa (ESP32 Dev Module ou NodeMCU/D1 mini) e grave.
    2. Abra o Monitor Serial em 115200.
    3. Leia o RESUMO no final: ele aponta o problema provavel.
    4. Teste de sinal: deixe a outra placa tambem em diagnostico (este sketch,
       ou 'd' no sketch de producao). Cada uma envia o proprio diagnostico de
       pinagem para a outra e, quando se ouvem, roda sozinho um teste de ida e
       volta (20 pings) com perda, RSSI e SNR nos dois sentidos e um veredito.
  Comandos no Monitor Serial: 'd' repete o diagnostico, 's' repete o teste de sinal.
*/
#if defined(ARDUINO_ARCH_ESP8266)
#define DIAG_MEDIR_VCC 1  // aqui o A0 esta livre: mede o 3V3 da placa
#endif
#include "DiagnosticoLoRa.h"

#ifdef DIAG_MEDIR_VCC
ADC_MODE(ADC_VCC);
#endif

void setup() {
  Serial.begin(115200);
  delay(1500);  // tempo para abrir o Monitor Serial
  diag::entrarModoDiagnostico(false);
}

void loop() {}
