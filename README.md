# MudaControl · Estação de umidade do solo

O **ESP8266 fica no campo**. Ele lê o HW-390 v2.00 em A0 a cada 10 segundos e envia a medição por LoRa. O **ESP32 fica ao alcance de uma rede Wi-Fi de 2,4 GHz**. Ele confirma o recebimento pelo rádio e publica o estado da estação no ThingSpeak a cada 30 segundos. O painel consulta o canal pela internet. Você pode acessá-lo pelo celular usando dados móveis, sem abrir portas no roteador.

## Ligações

As tabelas consideram um NodeMCU ESP8266 ou D1 mini, um DevKit **ESP32 clássico (WROOM-32)** e dois rádios SPI da família SX127x compatíveis com a biblioteca LoRa. Confira o modelo impresso na placa. Os DevKits ESP32-C3, S2 e S3 têm outra pinagem.

Monte com as placas desligadas. Cada rádio deve compartilhar o GND com seu próprio microcontrolador. Conecte a antena apropriada ao terminal ANT de cada rádio antes de ligar as placas. Use alimentação e sinais de 3,3 V para o rádio. [Ligação dos módulos SX127x](https://github.com/sandeepmistry/arduino-LoRa#semtech-sx1276777879-wiring)

| Terminal do rádio | ESP8266 de campo | ESP32 da base |
| --- | --- | --- |
| VCC / 3V3 | 3V3 | 3V3 |
| GND | GND | GND |
| SCK / SCLK | D5 · GPIO14 | GPIO18 |
| MISO | D6 · GPIO12 | GPIO19 |
| MOSI | D7 · GPIO13 | GPIO23 |
| NSS / CS | D8 · GPIO15 | GPIO27 |
| RESET / RST | D2 · GPIO4 | GPIO14 |
| DIO0 | D1 · GPIO5 | GPIO26 |

| Componente | Ligação |
| --- | --- |
| HW-390 VCC e GND | 3V3 e GND do ESP8266, seguindo as inscrições do sensor |
| HW-390 AO / AOUT (em algumas placas, AUOT) | Entrada A0 do ESP8266, com a adaptação de tensão abaixo |
| LED externo do ESP8266 | D0 / GPIO16 → resistor de 330 Ω → ânodo do LED. Cátodo → GND do ESP8266 |
| LED externo do ESP32 | GPIO25 → resistor de 330 Ω → ânodo do LED. Cátodo → GND do ESP32 |

**Confira a tensão permitida em A0 antes de ligar AO.** O ADC do ESP8266 puro aceita até **1,0 V**. Algumas placas incluem um divisor próprio. Por exemplo, na LOLIN D1 mini v3.1, o fabricante especifica **3,2 V** na entrada A0. Confira o esquema da sua revisão de placa e a tensão máxima de saída do sensor alimentado a 3,3 V. Faça a ligação direta somente quando a faixa do sensor couber na da placa. [ADC do ESP8266](https://arduino-esp8266.readthedocs.io/en/stable/reference.html#analog-input) · [Pinagem da D1 mini](https://docs.wemos.cc/en/latest/d1/d1_mini_3.1.0.html)

Se A0 aceitar até 1,0 V, ou se você ainda não identificou a revisão, use **AO → 27 kΩ → A0** e **A0 → 10 kΩ → GND**. Com 3,3 V em AO, esse divisor entrega cerca de 0,89 V a uma entrada de alta impedância. Meça o ponto médio em relação ao GND antes de conectá-lo. Faça a calibração com a ligação definitiva, pois o divisor altera a escala do ADC. Mantenha o conector e a eletrônica do HW-390 acima do solo e fora da água.

## Preparar o canal privado

1. Entre no ThingSpeak com sua conta MathWorks e abra **Channels → My Channels → New Channel**. Dê um nome ao canal, habilite os sete campos na ordem da tabela e clique em **Save Channel**. [Criar um canal](https://www.mathworks.com/help/thingspeak/collect-data-in-a-new-channel.html)
2. Em **Sharing**, selecione o acesso privado. Anote o **Channel ID**. Na aba **API Keys**, separe a **Write API Key** para o ESP32 e a **Read API Key** para o painel. [Permissões de leitura e de escrita](https://www.mathworks.com/help/thingspeak/channel-control.html)

| Campo | Nome sugerido | O que representa |
| --- | --- | --- |
| Field 1 | Umidade relativa do solo (%) | Índice de 0 a 100 entre as referências de solo seco e úmido. Aguarda a calibração |
| Field 2 | ADC | Leitura bruta do HW-390 em A0, de 0 a 1023 |
| Field 3 | RSSI (dBm) | Potência do sinal LoRa recebido no ESP32 |
| Field 4 | SNR (dB) | Relação sinal-ruído do pacote recebido |
| Field 5 | Enlace LoRa | 1 quando o ESP32 recebeu um pacote válido recentemente, 0 após perda de contato ou enquanto aguarda o primeiro pacote |
| Field 6 | Sequência | Número de sequência transmitido pelo nó de campo |
| Field 7 | Idade da leitura (s) | Tempo entre a recepção LoRa e a preparação do registro pelo gateway, quando disponível |

## Gravar as placas

O PDF de bancada acompanha o teste manual de PING/PONG. Para monitorar o solo, grave o sketch de campo no ESP8266 e o sketch de gateway no ESP32 conforme os passos abaixo.

1. Em **Arquivo → Preferências** da Arduino IDE, inclua os endereços abaixo em **URLs adicionais para Gerenciadores de Placas**, um por linha. Pelo **Gerenciador de Placas**, instale **esp8266** (3.1.2) por *ESP8266 Community* e **esp32** (4.0.0) por *Espressif Systems*. [Instalação do ESP8266](https://arduino-esp8266.readthedocs.io/en/stable/installing.html) · [Instalação do ESP32](https://docs.espressif.com/projects/arduino-esp32/en/latest/installing.html)

   ```text
   https://arduino.esp8266.com/stable/package_esp8266com_index.json
   https://espressif.github.io/arduino-esp32/package_esp32_index.json
   ```

2. No **Gerenciador de Bibliotecas**, instale **LoRa** por *Sandeep Mistry*, versão 0.8.0. [Biblioteca LoRa](https://github.com/sandeepmistry/arduino-LoRa)
3. Em cada sketch, confira `FREQUENCIA_HZ`. O projeto parte dos **433 MHz** e dos **5 dBm** do teste de bancada. Use rádios e antenas da mesma banda nas duas pontas e selecione uma frequência compatível com o módulo e permitida para o local de operação.
4. Para o campo, selecione **NodeMCU 1.0 (ESP-12E Module)** ou a sua **LOLIN(WEMOS) D1 mini**, escolha a porta USB correspondente e carregue o [sketch do ESP8266](teste_lora_esp8266/teste_lora_esp8266.ino). Os envios começam automaticamente.
5. Na pasta do gateway, copie `segredos.exemplo.h` para `segredos.h` se este último ainda não existir. Preencha `WIFI_SSID`, `WIFI_SENHA` e `THINGSPEAK_WRITE_KEY` em `segredos.h` e salve antes de compilar e carregar. Para testar apenas o rádio, use uma cópia com os valores vazios. Guarde a cópia preenchida somente no computador e no firmware do ESP32. [Modelo de configuração](gateway_esp32/segredos.exemplo.h)
6. Para a base, selecione **ESP32 Dev Module**. Em **Ferramentas > Partition Scheme**, escolha **Huge APP (3MB No OTA/1MB SPIFFS)**. O Wi-Fi e o HTTPS ocupam quase todo o espaço reservado ao programa no esquema padrão (92%); com Huge APP o gateway usa cerca de 38%. O projeto não usa atualização OTA. Escolha sua porta e carregue o [sketch do ESP32](gateway_esp32/gateway_esp32.ino). Abra os monitores seriais a **115200 baud**. Para publicar, o ESP32 precisa de internet, acesso a NTP para acertar o relógio e HTTPS para o ThingSpeak.

## Calibrar o HW-390

1. Comece com `ADC_SECO` e `ADC_UMIDO` no valor de fábrica do sketch (`-1`). Abra o Monitor Serial do ESP8266. Já é possível acompanhar o valor ADC no campo e no painel.
2. Insira a haste no **substrato seco** usado no cultivo, na profundidade de trabalho. Espere a leitura estabilizar, anote algumas amostras e use a mediana para `ADC_SECO`.
3. Umedeça o mesmo substrato por completo e deixe escorrer o excesso. Repita a medição com a mesma profundidade e use a mediana para `ADC_UMIDO`. Se os valores seco e úmido forem praticamente iguais, confira o contato da haste com o solo, AO, GND e o divisor.
4. Preencha as duas constantes no sketch de campo e grave novamente o ESP8266. Nas leituras seguintes, os extremos passam a representar **0%** e **100%** naquele substrato. Esse índice serve para comparar a secagem entre regas. Medir teor volumétrico de água exige outra calibração.

## Acessar o dashboard

Abra o painel no computador ou celular e entre com a conta proprietária do site. [Abrir o dashboard MudaControl](https://mudacontrol-estacao-de-campo.workspace-de-7092.chatgpt.site)

O painel começa em **Demonstração**, com leituras simuladas. Clique em **Conectar canal** e informe o **Channel ID** e a **Read API Key** para acompanhar a estação. A conexão vale para a sessão do navegador. Informe os dados novamente ao abrir em outro dispositivo. A chave de escrita e a senha do Wi-Fi pertencem exclusivamente ao firmware do gateway.

Se o ESP32 continuar publicando enquanto o rádio perder contato, o painel mostra **Gateway online** e **Enlace LoRa sem sinal**. Após 90 segundos sem publicação, mostra **Gateway sem atualização** e o estado do rádio passa a **Desconhecido**. O histórico mantém o horário das leituras anteriores.

Para hospedar uma cópia em uma conta própria, o painel é estático e está pronto na pasta [dashboard/dist](dashboard/dist). No plano gratuito do Cloudflare Pages, crie um projeto de *Direct Upload*, envie essa pasta com `index.html` na raiz e abra o endereço HTTPS fornecido. Envie apenas os arquivos do painel. [Publicação por upload](https://developers.cloudflare.com/pages/get-started/direct-upload/) · [Limites do plano gratuito](https://developers.cloudflare.com/pages/platform/limits/)

O **ThingSpeak** atende ao projeto não comercial com até quatro canais, três milhões de mensagens por ano e intervalo mínimo de 15 segundos por canal. Uma base enviando a cada 30 segundos usa cerca de 1,05 milhão de mensagens por ano. O **Adafruit IO Free** é uma alternativa com dashboards prontos, 10 feeds, retenção de 30 dias e até 30 pontos por minuto. A integração entregue usa o ThingSpeak. [Licença do ThingSpeak](https://thingspeak.mathworks.com/pages/license_faq) · [Planos do Adafruit IO](https://io.adafruit.com/api/docs/)

## Teste de bancada e de acesso remoto

No Monitor Serial do ESP32, `Gateway aguardando leitura do campo` indica que a inicialização do rádio terminou. Cada `RX #` indica uma medição válida. No ESP8266, o `ACK #` correspondente confirma a ida e a volta. A mensagem `Wi-Fi conectado` confirma a associação à rede, e `ThingSpeak: entrada` seguida de um número confirma que o canal aceitou uma publicação. O gateway também publica seu estado enquanto aguarda a primeira medição.

### Diagnóstico LoRa pelo Monitor Serial

Abra os dois monitores a **115200 baud**. Na partida, compare as linhas `[INFO]` das duas placas. Quando aparecer `[LOG]`, compare a sequência do `TX #` no campo com a do `RX #` na base. O tempo em milissegundos começa na inicialização de cada placa.

| Evento | O que verificar |
| --- | --- |
| `INIT_SPI` / `INIT_MODO_RX` | O primeiro indica falha na identificação do módulo. O segundo indica que a leitura do registrador de modo não confirmou a recepção contínua. Nos SX127x deste projeto, a versão esperada é `0x12`. Valores repetidos de `0x00` ou `0xFF` pedem revisão de 3V3, GND, NSS, RST e fios SPI. |
| `TX_OCUPADO` / `TX_FIFO` / `TX_SEM_TXDONE_500MS` | Falha local ao começar o pacote, ao escrever seus bytes ou ao aguardar o término de transmissão. O tipo `D` é a medição e `A` é a confirmação. Confira a alimentação e o SPI da placa que registrou o erro. |
| `RX_CRC` / `RX_TAMANHO` / `RX_INCOMPLETO` | O rádio indicou recepção, mas o CRC falhou, o tamanho divergiu dos 11 bytes esperados ou a leitura dos bytes ficou incompleta. |
| `RX_PROTOCOLO` / `RX_TIPO` / `RX_DADOS` | Chegou um pacote com assinatura/versão, tipo ou valores incompatíveis. Confira se as duas placas estão com os sketches de telemetria. |
| `ACK_AUSENTE` / `ACK_INESPERADO` | No primeiro caso o TX local terminou, mas até o próximo envio faltou um ACK correspondente. Procure a mesma sequência no ESP32 e veja se ele enviou a resposta. O segundo mostra o que foi enviado e o que voltou. |
| `RX_SEM_LEITURA` | O ESP32 aguarda a primeira leitura válida ou perdeu o enlace. Compare com o log do ESP8266. Se o TX local terminar e a base continuar em silêncio, confira antenas, banda e distância. |

### Diagnóstico do rádio

O diagnóstico testa o rádio de uma placa sem depender da outra. Ele não usa a biblioteca LoRa: acessa os registradores do SX127x diretamente, com a pinagem da tabela de ligações. Toda a lógica está em `DiagnosticoLoRa.h`. Há uma cópia idêntica do arquivo em cada pasta de sketch; ao alterar uma, copie para as outras. Há duas formas de abrir o diagnóstico:

- **Nos sketches de produção** (gateway e ESP8266): com a placa ligada e o Monitor Serial aberto a **115200 baud**, digite `d`. O programa normal para e o diagnóstico começa. Digite `q` para reiniciar a placa e voltar ao programa normal. O `d` também funciona enquanto a placa repete `Falha ao iniciar LoRa`. No gateway, as mensagens de Wi-Fi da tarefa da nuvem podem aparecer no meio do diagnóstico.
- **No [sketch só de diagnóstico](diagnostico_lora/diagnostico_lora.ino)**: o diagnóstico começa ao ligar. No ESP8266, esse sketch também mede o 3V3; na produção, o A0 fica com o sensor e o 3V3 não é medido.

1. Deixe o módulo LoRa ligado, com a antena instalada, e abra o diagnóstico de uma das formas acima.
2. Cada etapa mostra `[OK]`, `[AVISO]` ou `[FALHA]`. As etapas testam: curtos nos pinos, comunicação SPI (por software e por hardware), pino RST, estabilidade dos contatos, saída do modo sleep (oscilador), transmissão com tempo no ar, pino DIO0 e ruído.
3. A linha `PROBLEMA PROVAVEL` do resumo aponta o sinal e o GPIO a conferir.
4. O rádio não mede a antena sozinho. Para testar a antena, use o teste de sinal abaixo.

**Teste de sinal com as duas placas.** Coloque as duas placas em diagnóstico (`d` em cada Monitor Serial, ou o sketch só de diagnóstico) e deixe ambas ligadas, com um Monitor Serial aberto para cada uma.
- Cada placa envia um `HELLO` a cada ~3 s com o próprio diagnóstico de pinagem e com o RSSI/SNR com que ouve a outra. As linhas `[RX] HELLO` mostram o sinal nos dois sentidos de forma contínua.
- Quando uma placa ouve a outra pela primeira vez, as duas mostram uma tabela com o diagnóstico de pinagem de ambas. Em seguida, a placa de menor id inicia sozinha um teste de 20 pings de ida e volta.
- O resultado aparece nos dois monitores. Ele mostra a pinagem das duas placas, a perda, o RSSI e o SNR em cada sentido, e um veredito:

| Veredito | Significado |
| --- | --- |
| `ENLACE OK` | Rádios e antenas das duas placas funcionam |
| `Sinal fraco` | Abaixo de −90 dBm com as placas a menos de 2 m: antena desconectada, fora do pino ANT, de outra banda ou caixa metálica. Para descobrir em qual placa, troque as antenas entre elas e repita |
| `So um sentido funciona` / `Assimetria` | Transmissor (PA, 3V3 caindo no TX) de uma placa ou receptor da outra. Não é só a antena, porque ela vale igual nos dois sentidos |
| `Perda de ate X%` | Sinal no limite, interferência ou mau contato intermitente |

Digite `s` no Monitor Serial para repetir o teste de sinal, `d` para repetir o diagnóstico e, nos sketches de produção, `q` para voltar ao programa normal. Se o ESP8266 não imprimir nada, verifique o D8/GPIO15 (NSS): ele precisa estar em nível baixo na partida.

Se houver `RX #` seguido de `Wi-Fi: desconexao 201 (NO_AP_FOUND)`, confira se o ponto de acesso anuncia a rede de 2,4 GHz no local do ESP32 e se o nome coincide exatamente com `WIFI_SSID`, incluindo espaços e maiúsculas. Ao alterar `segredos.h`, salve o arquivo, recompile e carregue o gateway.

| Ação | Resultado esperado |
| --- | --- |
| Ligue as duas placas com as antenas instaladas | Cada LED pisca (0,5 s aceso e 0,5 s apagado) enquanto aguarda comunicação. O ESP32 fica aceso continuamente após receber uma medição válida, e o ESP8266 após receber a confirmação correspondente |
| Umedeça o substrato com o sensor instalado | O ADC muda no Monitor Serial em até um ciclo de 10 s. Após calibrar, o percentual acompanha a mudança. O painel recebe a última leitura publicada pela base |
| Desligue só o ESP8266 | Cerca de 35 s após o último pacote, o LED do ESP32 começa a piscar. Mantida a internet, a próxima publicação informa enlace perdido. O painel pode levar mais um ciclo de consulta para exibi-lo |
| Religue o ESP8266 e, após restabelecer a comunicação, desligue só o ESP32 | O LED do ESP8266 começa a piscar após 35 s sem confirmação. Ao religar a base, os dois LEDs voltam a ficar acesos com a próxima troca válida |
| Com as duas placas ligadas e em alcance, interrompa apenas o Wi-Fi do gateway | Os dois LEDs continuam acesos enquanto as placas trocam medições e confirmações por LoRa. O horário da última publicação para de avançar. A base volta a publicar quando recuperar internet |
| No celular, desligue o Wi-Fi e abra o painel pelos dados móveis | O mesmo canal exibe as leituras. Confira o horário da última publicação para confirmar que está vendo dados recentes |
