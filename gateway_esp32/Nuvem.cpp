#include "Nuvem.h"
#include <WiFi.h>
#include <esp_crt_bundle.h>
#include <esp_http_client.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <time.h>
#include <ctype.h>

#include "segredos.h"  // Copie segredos.exemplo.h para este nome antes de compilar.

static QueueHandle_t fila;
constexpr uint32_t PUBLICACAO_MS = 30000;

struct Resposta {
  char texto[24] = {};
  size_t usados = 0;
  bool longa = false;
};

static esp_err_t lerResposta(esp_http_client_event_t* evento) {
  if (evento->event_id == HTTP_EVENT_ON_DATA) {
    auto& resposta = *static_cast<Resposta*>(evento->user_data);
    if (evento->data_len >= 0 &&
        static_cast<size_t>(evento->data_len) < sizeof(resposta.texto) - resposta.usados) {
      memcpy(resposta.texto + resposta.usados, evento->data, evento->data_len);
      resposta.usados += evento->data_len;
      resposta.texto[resposta.usados] = '\0';
    } else {
      resposta.longa = true;
    }
  }
  return ESP_OK;
}

static bool entradaCriada(Resposta& resposta) {
  if (resposta.longa || !isdigit(static_cast<unsigned char>(resposta.texto[0]))) return false;
  char* fim;
  unsigned long entrada = strtoul(resposta.texto, &fim, 10);
  while (isspace(static_cast<unsigned char>(*fim))) ++fim;
  return entrada > 0 && *fim == '\0';
}

static void publicar() {
  LeituraRadio leitura{};
  const bool recebeu = xQueuePeek(fila, &leitura, 0) == pdTRUE;
  const int64_t idade = esp_timer_get_time() / 1000 - leitura.recebidaMs;
  const bool conectado = recebeu && idade < PERDA_MS;
  String campos = conectado ? "field5=1" : "field5=0";
  if (recebeu) {
    campos += "&field7=";
    campos += String(static_cast<unsigned long>(idade / 1000));
  }
  if (conectado) {
    campos += "&field2=" + String(leitura.adc);
    campos += "&field3=" + String(leitura.rssi);
    campos += "&field4=" + String(leitura.snr, 2);
    campos += "&field6=" + String(leitura.sequencia);
    if (leitura.umidade <= 100) campos += "&field1=" + String(leitura.umidade);
    if (leitura.temperatura != INT16_MIN) campos += "&field8=" + String(leitura.temperatura / 10.0f, 1);
  }

  Resposta resposta;
  esp_http_client_config_t config{};
  config.url = "https://api.thingspeak.com/update";
  config.method = HTTP_METHOD_POST;
  config.timeout_ms = 7000;
  config.crt_bundle_attach = esp_crt_bundle_attach;
  config.disable_auto_redirect = true;
  config.event_handler = lerResposta;
  config.user_data = &resposta;
  esp_http_client_handle_t http = esp_http_client_init(&config);
  if (!http) {
    Serial.println(F("Falha ao iniciar HTTPS."));
    return;
  }
  esp_http_client_set_header(http, "Content-Type", "application/x-www-form-urlencoded");
  esp_http_client_set_header(http, "THINGSPEAKAPIKEY", THINGSPEAK_WRITE_KEY);
  esp_http_client_set_post_field(http, campos.c_str(), campos.length());
  const esp_err_t resultado = esp_http_client_perform(http);
  const int status = esp_http_client_get_status_code(http);
  if (resultado == ESP_OK && status == 200 && entradaCriada(resposta)) {
    Serial.printf("ThingSpeak: entrada %s\n", resposta.texto);
  } else {
    Serial.printf("ThingSpeak: publicacao falhou (%s, HTTP %d). Verifique a chave e a rede.\n",
                  esp_err_to_name(resultado), status);
  }
  esp_http_client_cleanup(http);
}

static void tarefaNuvem(void*) {
  Serial.println(F("Wi-Fi: conectando para publicar no ThingSpeak."));
  WiFi.onEvent([](WiFiEvent_t, WiFiEventInfo_t info) {
    const auto motivo = static_cast<wifi_err_reason_t>(info.wifi_sta_disconnected.reason);
    Serial.printf("Wi-Fi: desconexao %u (%s).\n", (unsigned)motivo, WiFi.STA.disconnectReasonName(motivo));
  }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_SENHA);
  configTime(0, 0, "pool.ntp.org", "time.cloudflare.com");
  uint32_t ultimaTentativaWifi = millis();
  uint32_t ultimaPublicacao = millis() - PUBLICACAO_MS;
  bool wifiConectado = false;
  for (;;) {
    const uint32_t agora = millis();
    const wl_status_t estado = WiFi.status();
    if (estado != WL_CONNECTED) {
      wifiConectado = false;
      if (agora - ultimaTentativaWifi >= 20000) {
        ultimaTentativaWifi = agora;
        WiFi.reconnect();
        Serial.printf("Reconectando Wi-Fi (status %d).\n", (int)estado);
      }
    } else {
      if (!wifiConectado) {
        Serial.println(F("Wi-Fi conectado."));
        wifiConectado = true;
      }
      if (agora - ultimaPublicacao >= PUBLICACAO_MS) {
        ultimaPublicacao = agora;
        if (time(nullptr) > 1700000000) publicar();
        else Serial.println(F("Aguardando sincronizacao NTP para iniciar HTTPS."));
      }
    }
    vTaskDelay(pdMS_TO_TICKS(500));
  }
}

void iniciarNuvem() {
  if (!WIFI_SSID[0] || !THINGSPEAK_WRITE_KEY[0]) {
    Serial.printf("ThingSpeak desativado nesta compilacao: WIFI_SSID %s, THINGSPEAK_WRITE_KEY %s.\n",
                  WIFI_SSID[0] ? "preenchido" : "vazio", THINGSPEAK_WRITE_KEY[0] ? "preenchida" : "vazia");
    return;
  }
  fila = xQueueCreate(1, sizeof(LeituraRadio));
  if (!fila || xTaskCreate(tarefaNuvem, "ThingSpeak", 12288, nullptr, 1, nullptr) != pdPASS) {
    Serial.println(F("Memoria insuficiente para publicar no ThingSpeak."));
    if (fila) vQueueDelete(fila);
    fila = nullptr;
  }
}

void atualizarNuvem(const LeituraRadio& leitura) {
  if (fila) xQueueOverwrite(fila, &leitura);
}
