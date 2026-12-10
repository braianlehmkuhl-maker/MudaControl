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

### Sensor de temperatura DHT11 (ESP8266 de campo)

| DHT11 | ESP8266 de campo |
| --- | --- |
| VCC / + | 3V3 |
| DATA / OUT / S | **D4 · GPIO2** |
| GND / − | GND |
| Resistor de 10 kΩ | Entre DATA e 3V3 (pull-up). Módulos de 3 pinos em placa já trazem esse resistor |

No DHT11 "solto", de 4 pinos e com a grade virada para você, os pinos são, da esquerda para a direita: **1 VCC**, **2 DATA**, **3 sem ligação** e **4 GND**. Alimente com **3,3 V**: com 5 V o pull-up levaria 5 V ao GPIO2, acima do limite do ESP8266. O GPIO2 também é o pino do LED azul do módulo ESP-12, que pode piscar rapidamente a cada leitura, e precisa estar em nível alto no boot, o que o pull-up já garante. Instale o sensor à sombra, junto às mudas e longe do sol direto e da rega, para medir a temperatura do ar e não a do sol.

**Confira a tensão permitida em A0 antes de ligar AO.** O ADC do ESP8266 puro aceita até **1,0 V**. Algumas placas incluem um divisor próprio. Por exemplo, na LOLIN D1 mini v3.1, o fabricante especifica **3,2 V** na entrada A0. Confira o esquema da sua revisão de placa e a tensão máxima de saída do sensor alimentado a 3,3 V. Faça a ligação direta somente quando a faixa do sensor couber na da placa. [ADC do ESP8266](https://arduino-esp8266.readthedocs.io/en/stable/reference.html#analog-input) · [Pinagem da D1 mini](https://docs.wemos.cc/en/latest/d1/d1_mini_3.1.0.html)

Se A0 aceitar até 1,0 V, ou se você ainda não identificou a revisão, use **AO → 27 kΩ → A0** e **A0 → 10 kΩ → GND**. Com 3,3 V em AO, esse divisor entrega cerca de 0,89 V a uma entrada de alta impedância. Meça o ponto médio em relação ao GND antes de conectá-lo. Faça a calibração com a ligação definitiva, pois o divisor altera a escala do ADC. Mantenha o conector e a eletrônica do HW-390 acima do solo e fora da água.

## Preparar o canal

1. Entre no ThingSpeak com sua conta MathWorks e abra **Channels → My Channels → New Channel**. Dê um nome ao canal, habilite os oito campos na ordem da tabela e clique em **Save Channel**. [Criar um canal](https://www.mathworks.com/help/thingspeak/collect-data-in-a-new-channel.html)
2. Em **Sharing**, selecione **Share channel view with everyone** (canal público). Assim o painel lê o canal sem nenhuma chave no site; qualquer pessoa com o Channel ID vê as leituras, mas só quem tem a **Write API Key** publica. Anote o **Channel ID** e, na aba **API Keys**, separe a **Write API Key** para o ESP32. [Permissões de leitura e de escrita](https://www.mathworks.com/help/thingspeak/channel-control.html)

| Campo | Nome sugerido | O que representa |
| --- | --- | --- |
| Field 1 | Umidade relativa do solo (%) | Índice de 0 a 100 entre as referências de solo seco e úmido. Aguarda a calibração |
| Field 2 | ADC | Leitura bruta do HW-390 em A0, de 0 a 1023 |
| Field 3 | RSSI (dBm) | Potência do sinal LoRa recebido no ESP32 |
| Field 4 | SNR (dB) | Relação sinal-ruído do pacote recebido |
| Field 5 | Enlace LoRa | 1 quando o ESP32 recebeu um pacote válido recentemente, 0 após perda de contato ou enquanto aguarda o primeiro pacote |
| Field 6 | Sequência | Número de sequência transmitido pelo nó de campo |
| Field 7 | Idade da leitura (s) | Tempo entre a recepção LoRa e a preparação do registro pelo gateway, quando disponível |
| Field 8 | Temperatura do ar (°C) | Leitura do DHT11 no nó de campo, com uma casa decimal. Fica vazia quando o sensor não responde |

Em um canal que já existe, abra **Channel Settings**, marque **Field 8**, dê o nome *Temperatura do ar (°C)* e clique em **Save Channel**. Sem isso, o ThingSpeak descarta a temperatura e o painel avisa que o Field 8 está desabilitado. A umidade do ar medida pelo DHT11 aparece nos monitores seriais das duas placas, mas não é publicada, porque o canal gratuito tem só oito campos.

## Gravar as placas

O PDF de bancada acompanha o teste manual de PING/PONG. Para monitorar o solo, grave o sketch de campo no ESP8266 e o sketch de gateway no ESP32 conforme os passos abaixo.

1. Em **Arquivo → Preferências** da Arduino IDE, inclua os endereços abaixo em **URLs adicionais para Gerenciadores de Placas**, um por linha. Pelo **Gerenciador de Placas**, instale **esp8266** (3.1.2) por *ESP8266 Community* e **esp32** (4.0.0) por *Espressif Systems*. [Instalação do ESP8266](https://arduino-esp8266.readthedocs.io/en/stable/installing.html) · [Instalação do ESP32](https://docs.espressif.com/projects/arduino-esp32/en/latest/installing.html)

   ```text
   https://arduino.esp8266.com/stable/package_esp8266com_index.json
   https://espressif.github.io/arduino-esp32/package_esp32_index.json
   ```

2. No **Gerenciador de Bibliotecas**, instale **LoRa** por *Sandeep Mistry*, versão 0.8.0, e **DHT sensor library** por *Adafruit* (1.4.x), aceitando a instalação da dependência **Adafruit Unified Sensor**. [Biblioteca LoRa](https://github.com/sandeepmistry/arduino-LoRa) · [Biblioteca DHT](https://github.com/adafruit/DHT-sensor-library)
3. Em cada sketch, confira `FREQUENCIA_HZ`. O projeto usa **433 MHz**, **SF9** e **17 dBm**, configurados para alcance em `LORA_SF` e `LORA_POTENCIA_DBM` no `RadioCampo.h`. As duas placas e o `DiagnosticoLoRa.h` precisam usar os mesmos valores. O quadro LoRa está na **versão 2** do protocolo (14 bytes, com temperatura e umidade do ar): grave as duas placas com o código atual, pois uma placa na versão antiga descarta os pacotes da outra com `RX_PROTOCOLO`. Use rádios e antenas da mesma banda nas duas pontas e selecione uma frequência e uma potência permitidas para o local de operação (confira os limites da Anatel). Com 17 dBm, o módulo consome até ~120 mA durante a transmissão: um capacitor de 100 µF entre VCC e GND do módulo evita quedas de tensão.
4. Para o campo, selecione **NodeMCU 1.0 (ESP-12E Module)** ou a sua **LOLIN(WEMOS) D1 mini**, escolha a porta USB correspondente e carregue o [sketch do ESP8266](endpoint_esp8266/teste_lora_esp8266/teste_lora_esp8266.ino). Os envios começam automaticamente.
5. Na pasta do gateway, copie `segredos.exemplo.h` para `segredos.h` se este último ainda não existir. Preencha `WIFI_SSID`, `WIFI_SENHA` e `THINGSPEAK_WRITE_KEY` em `segredos.h` e salve antes de compilar e carregar. Para testar apenas o rádio, use uma cópia com os valores vazios. Guarde a cópia preenchida somente no computador e no firmware do ESP32. [Modelo de configuração](gateway_esp32/segredos.exemplo.h)
6. Para a base, selecione **ESP32 Dev Module**. Em **Ferramentas > Partition Scheme**, escolha **Huge APP (3MB No OTA/1MB SPIFFS)**. O Wi-Fi e o HTTPS ocupam quase todo o espaço reservado ao programa no esquema padrão (92%); com Huge APP o gateway usa cerca de 38%. O projeto não usa atualização OTA. Escolha sua porta e carregue o [sketch do ESP32](gateway_esp32/gateway_esp32.ino). Abra os monitores seriais a **115200 baud**. Para publicar, o ESP32 precisa de internet, acesso a NTP para acertar o relógio e HTTPS para o ThingSpeak.

## Calibrar o HW-390

A umidade é um índice de 0% a 100% entre duas referências de ADC: o **substrato seco** (0%) e o **substrato úmido** (100%). No HW-390, quanto mais seco o solo, maior o ADC. Esse índice serve para comparar a secagem entre regas. Medir teor volumétrico de água exige outra calibração.

### Pelo painel (recomendado, sem regravar)

A seção **Calibração do sensor** do painel tem um assistente em três etapas. Ele mostra o ADC ao vivo num minigráfico e só libera a captura quando a leitura estabiliza: as 4 últimas leituras novas, cerca de 2 minutos, precisam variar no máximo 12 pontos de ADC.

1. Clique em **Iniciar calibração** (ou em **Abrir o assistente de calibração**, dentro de **Ajustar umidade**).
2. **Solo seco:** insira a haste no **substrato seco** usado no cultivo, na profundidade de trabalho, e não toque nela. Quando a barra ficar verde, clique em **Capturar seco**.
3. **Solo úmido:** molhe o mesmo substrato até escorrer, espere 10 a 15 minutos para drenar e recoloque a haste na mesma profundidade. Quando estabilizar, clique em **Capturar úmido**.
4. **Conferir e salvar:** o painel mostra seco, úmido, a sensibilidade (ADC por ponto percentual) e a leitura atual já convertida. Ele avisa se a diferença for pequena, se as etapas parecerem invertidas ou se os valores ficaram muito diferentes da calibração anterior. Clique em **Salvar calibração**: a umidade de todo o histórico é recalculada pelo ADC (Field 2).

O resumo da seção mostra a calibração em uso e o **histórico de calibrações**, com as últimas 8 calibrações. Em cada uma, **Usar** volta àqueles valores. Se precisar, **Capturar sem esperar** aceita a mediana das leituras disponíveis antes de estabilizar. Os valores também podem ser digitados em **Ajustar umidade**.

Em **Ajustar umidade**, escolha a **Espécie da muda** para preencher a faixa ideal sugerida, ou digite mínimo e máximo (padrão 40–70%), e clique em **Salvar**. O painel mostra o estado **Seco**, **Ideal** ou **Encharcado** e sombreia a faixa no gráfico.

| Espécie | Faixa sugerida | Motivo |
| --- | --- | --- |
| Imbuia (*Ocotea porosa*) | 55–85% | Ocorre em região sem estação seca e pede irrigação moderada com sombra no viveiro: substrato sempre úmido, sem encharcar |
| Araucária (*Araucaria angustifolia*) | 50–80% | Consome bastante água em tubete, mas a plântula sofre com o substrato saturado nos primeiros meses |
| Pinus (*P. taeda* / *P. elliottii*) | 45–80% | Conífera mais tolerante à seca, que cresce menos com o substrato encharcado |
| Pinus em rustificação | 35–60% | Substrato mais seco nos 1–2 meses antes do plantio para endurecer a muda |

As faixas são um ponto de partida. Elas vêm das metas de irrigação de viveiros de mudas em recipiente (regar quando o peso cai a 75–80% do peso logo após a rega, ou 65–70% na rustificação), convertidas para o índice do painel, e das características de cada espécie. Não há um valor medido com este sensor para essas espécies. Logo após a rega a leitura passa do máximo por algumas horas, o que é normal. Ajuste a faixa observando as mudas: murcha ou pontas secas pedem um mínimo maior, e amarelecimento ou fungos no colo pedem um máximo menor.

Os ajustes ficam salvos no navegador do aparelho, mesmo depois de fechá-lo. Em outro celular ou computador, repita os valores em **Ajustar umidade**. Para voltar ao percentual calculado pelo ESP8266, use **Limpar e usar a calibração do sensor (firmware)**.

### No firmware (opcional)

O ESP8266 também calcula um percentual com `ADC_SECO` e `ADC_UMIDO` do sketch de campo (hoje 800 e 400) e o publica no Field 1. O painel usa esse valor apenas quando não há calibração salva no navegador. Para alterá-lo, meça como acima pelo Monitor Serial, use a mediana das amostras, preencha as duas constantes e grave novamente o ESP8266.

## Acessar o dashboard

Abra o painel no computador ou celular: [braianlehmkuhl-maker.github.io/MudaControl](https://braianlehmkuhl-maker.github.io/MudaControl/)

O painel já abre conectado ao canal definido em [dashboard/dist/config.js](dashboard/dist/config.js) (hoje **3610069**), sem pedir dados. Isso exige o canal **público** no ThingSpeak; se ele estiver privado, o painel avisa e você pode informar a **Read API Key** em **Configurar canal** (vale para a sessão do navegador). Com `canal: ""` o painel abre em **Demonstração**, com leituras simuladas. A chave de escrita e a senha do Wi-Fi pertencem exclusivamente ao firmware do gateway.

Tudo se atualiza sozinho: as leituras a cada 30 s, o histórico longo a cada 5 min e, ao voltar para a aba no celular, na hora. Quando uma nova versão do painel é publicada, a página aberta recarrega sozinha em até 5 min.

O painel tem:

- **Temperatura do ar**: leitura do DHT11 (Field 8), com o estado **Adequada**, **Risco de geada** (até 4 °C) ou **Calor excessivo** (35 °C ou mais). A temperatura também aparece no gráfico de histórico (eixo da direita), na tabela e no CSV.
- **Umidade do solo**: valor atual, estado **Seco / Ideal / Encharcado** em relação à faixa ideal, barra com a faixa marcada e a origem da calibração (painel ou sensor). A ilustração mostra a muda da espécie escolhida em **Ajustar umidade** (imbuia, araucária ou pinus) e reage ao estado do solo: murcha no seco, balança no ideal e forma poça no encharcado.
- **Histórico de umidade**: períodos de 10 min, 30 min, 6 h, 24 h e 7 dias, com a faixa ideal sombreada. O período de 7 dias usa médias de 10 minutos calculadas pelo ThingSpeak. Linhas interrompidas indicam perda de enlace ou falta de publicação.
- **Exportar CSV**: baixa as leituras do período selecionado (data e hora, umidade, ADC, RSSI, SNR, enlace e sequência), com `;` como separador e vírgula decimal, pronto para o Excel.
- **Sinal LoRa**: RSSI (eixo esquerdo, dBm) e SNR (eixo direito, dB) no mesmo período, com a linha tracejada do limite de recepção do SF9 (−12,5 dB). Um SNR que se aproxima dessa linha indica que o enlace está perto do alcance máximo.
- **Calibração do sensor**: assistente guiado seco → úmido → conferir, com ADC ao vivo, detecção de estabilidade e histórico de calibrações (veja [Calibrar o HW-390](#calibrar-o-hw-390)).
- **Ajustar umidade**: espécie da muda, faixa ideal e digitação manual da calibração.

Se o ESP32 continuar publicando enquanto o rádio perder contato, o painel mostra **Gateway online** e **Enlace LoRa sem sinal**. Após 90 segundos sem publicação, mostra **Gateway sem atualização** e o estado do rádio passa a **Desconhecido**. O histórico mantém o horário das leituras anteriores.

### Publicação no GitHub Pages

O workflow [.github/workflows/pages.yml](.github/workflows/pages.yml) publica a pasta `dashboard/dist` a cada push em `main` que altere o painel (ou manualmente em **Actions → Publicar painel no GitHub Pages → Run workflow**). Na primeira vez, um administrador do repositório precisa abrir **Settings → Pages** e escolher **Source: GitHub Actions**. Depois disso, basta editar o painel e dar push: o site é atualizado em cerca de 1 minuto e as páginas abertas recarregam sozinhas.

Para hospedar em outro lugar, o painel é estático e está pronto na pasta [dashboard/dist](dashboard/dist). No plano gratuito do Cloudflare Pages, crie um projeto de *Direct Upload*, envie essa pasta com `index.html` na raiz e abra o endereço HTTPS fornecido. Envie apenas os arquivos do painel. [Publicação por upload](https://developers.cloudflare.com/pages/get-started/direct-upload/) · [Limites do plano gratuito](https://developers.cloudflare.com/pages/platform/limits/)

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
