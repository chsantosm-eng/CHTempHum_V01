#include <SPI.h>                                                                // Biblioteca de comunicação SPI
#include <WiFi.h>                                                               // Biblioteca para conexão Wi-Fi do ESP32
#include <PubSubClient.h>                                                       // Biblioteca cliente MQTT
#include <time.h>                                                               // Biblioteca para gerenciamento de data/hora (NTP)
#include <Adafruit_GFX.h>                                                       // Biblioteca gráfica base da Adafruit
#include <Adafruit_ST7789.h>                                                    // Driver específico do display TFT ST7789
#include <DHT.h>                                                                // Biblioteca do sensor de temperatura e umidade DHT

// ================= CONFIGURAÇÃO DE WI-FI E MQTT ==========                    // Início da seção de rede e broker
const char* WIFI_SSID   = "Sueli";                                              // Nome da rede Wi-Fi (SSID)
const char* WIFI_PASS   = "Su260269";                                           // Senha da rede Wi-Fi

const char* MQTT_BROKER = "broker.hivemq.com";                                  // Broker MQTT público gratuito
const int   MQTT_PORT   = 1883;                                                 // Porta padrão MQTT (TCP)
const char* TOPIC_DADOS = "chtemphum/v01/dados";                                // Tópico para envio do JSON com leituras
const char* TOPIC_CMD   = "chtemphum/v01/cmd";                                  // Tópico para receber comandos do app

#ifndef LED_BUILTIN                                                             // Verifica se a placa já define LED_BUILTIN
  #define LED_WIFI 2                                                            // Se não definir, usa o GPIO 2 como LED indicador
#else                                                                           // Caso a placa já defina LED_BUILTIN
  #define LED_WIFI LED_BUILTIN                                                  // Usa o LED interno padrão da placa
#endif                                                                          // Fim da verificação do LED

const long GMT_OFFSET_SEC      = -10800;                                        // Fuso horário de Brasília (UTC-3 em segundos)
const int  DAYLIGHT_OFFSET_SEC = 0;                                             // Ajuste de horário de verão (0 = desativado)

const int HORA_INICIAL = 8;                                                     // Hora inicial caso não haja internet
const int MIN_INICIAL  = 0;                                                     // Minuto inicial caso não haja internet
const int SEG_INICIAL  = 0;                                                     // Segundo inicial caso não haja internet
// =========================================================                    // Fim da seção de configuração de rede

// Pinos do Display TFT V1.1 2.8" (ST7789) no ESP32-S3                          // Definição da pinagem do display
#define TFT_CS    10                                                            // Pino Chip Select (CS) do display
#define TFT_DC     9                                                            // Pino Data/Command (DC) do display
#define TFT_RST   14                                                            // Pino Reset (RST) do display
#define TFT_MOSI  11                                                            // Pino MOSI (SDA/SDI) do barramento SPI
#define TFT_SCLK  12                                                            // Pino Clock (SCK/SCL) do barramento SPI

// Pino do sensor DHT11                                                         // Definição do sensor ambiental
#define DHTPIN    4                                                             // GPIO conectado ao pino DATA do DHT11
#define DHTTYPE   DHT11                                                         // Define o modelo do sensor como DHT11

// Pinos dos 3 botões físicos (ligados ao GND com INPUT_PULLUP)                  // Botões do lado oposto da placa
#define BTN_PIN_INICIAR  38                                                     // Botão INICIAR (ou +0.5C no modo ajuste)
#define BTN_PIN_PAUSAR   39                                                     // Botão PAUSAR (ou -0.5C | segurar 1.5s: ajuste)
#define BTN_PIN_RESET    40                                                     // Botão RESET (ou OK/PROX no modo ajuste)

Adafruit_ST7789 tft = Adafruit_ST7789(TFT_CS, TFT_DC, TFT_RST);                 // Cria o objeto 'tft' para controlar a tela
DHT dht(DHTPIN, DHTTYPE);                                                       // Cria o objeto 'dht' para ler o sensor
WiFiClient espClient;                                                           // Cria o cliente TCP sobre Wi-Fi
PubSubClient mqtt(espClient);                                                   // Cria o cliente MQTT usando o WiFiClient

// Cores RGB565                                                                 // Paleta de cores em formato 16 bits
#define COR_CINZA_ESCURO  0x4208                                                // Cor cinza escuro para fundo dos cards
#define COR_CINZA_GRADE   0x2104                                                // Cor cinza bem escuro para grade do gráfico
#define COR_CINZA_CLARO   0xC618                                                // Cor cinza claro para rótulos secundários
#define COR_AZUL_MARINHO  0x000F                                                // Cor azul marinho para a barra de título
#define COR_VERDE_ESCURO  0x03E0                                                // Cor verde escuro para botões inativos
#define COR_MARROM        0x7800                                                // Cor marrom/vermelho escuro para botão reset
#define COR_VERMELHO_ESC  0x4000                                                // Cor de fundo de alerta (fora da banda)

// Tela em Paisagem (320x240)                                                   // Dimensões e orientação da tela
#define ROTACAO  1                                                              // Rotação 1 = paisagem (320 largura x 240 altura)
#define SCREEN_W 320                                                            // Largura total da tela em pixels
#define SCREEN_H 240                                                            // Altura total da tela em pixels

// Área do Gráfico (ampliada aproveitando os botões menores)                    // Dimensões e posição do gráfico
#define GRAPH_X 30                                                              // Posição X inicial da moldura do gráfico
#define GRAPH_Y 76                                                              // Posição Y inicial da moldura do gráfico
#define GRAPH_W 254                                                             // Largura útil do gráfico em pixels
#define GRAPH_H 114                                                             // Altura útil do gráfico (maior com bts menores)

// Escalas dos eixos Y                                                          // Limites fixos de exibição no gráfico
#define TEMP_MIN 15.0                                                           // Temperatura mínima da escala esquerda (°C)
#define TEMP_MAX 45.0                                                           // Temperatura máxima da escala esquerda (°C)
#define HUM_MIN  20.0                                                           // Umidade mínima da escala direita (%)
#define HUM_MAX  100.0                                                          // Umidade máxima da escala direita (%)

// Banda de Temperatura (Limites ajustáveis)                                    // Faixa ideal configurada pelo usuário
float bandaTempMin = 20.0;                                                      // Limite inferior da banda de temperatura (°C)
float bandaTempMax = 30.0;                                                      // Limite superior da banda de temperatura (°C)

// Histórico de pontos (buffer circular)                                        // Armazena as últimas 60 leituras
#define MAX_PONTOS 60                                                           // Quantidade máxima de pontos no gráfico
float histTemp[MAX_PONTOS];                                                     // Vetor com o histórico de temperatura
float histHum[MAX_PONTOS];                                                      // Vetor com o histórico de umidade
char  histHora[MAX_PONTOS][9];                                                  // Vetor com a hora "HH:MM:SS" de cada leitura
int totalPontos = 0;                                                            // Quantidade atual de pontos armazenados
int indiceAtual = 0;                                                            // Índice de escrita no buffer circular

// Botões na tela (tamanho reduzido)                                            // Coordenadas e dimensões dos botões gráficos
#define BTN_Y 212                                                               // Posição Y dos botões (mais abaixo na tela)
#define BTN_W 96                                                                // Largura de cada botão
#define BTN_H 22                                                                // Altura reduzida de cada botão
#define BTN_INICIAR_X 10                                                        // Posição X do botão INICIAR
#define BTN_PAUSAR_X  112                                                       // Posição X do botão PAUSAR
#define BTN_RESET_X   214                                                       // Posição X do botão RESET

// Modos de operação                                                            // Máquina de estados do menu
int modoMenu = 0;                                                               // 0=Normal | 1=Ajusta Banda MIN | 2=Ajusta MAX

// Estado do sistema                                                            // Variáveis globais de controle
bool coletando = true;                                                          // Define se a coleta de dados está ativa
bool ntpSincronizado = false;                                                   // Indica se a hora real já veio da internet
bool wifiConfiguradoNTP = false;                                                // Evita reconfigurar o NTP a cada loop
float ultimaTemp = NAN;                                                         // Última temperatura válida lida do DHT11
float ultimaUmid = NAN;                                                         // Última umidade válida lida do DHT11

// Controle do LED, Wi-Fi e MQTT em segundo plano                               // Temporizadores não bloqueantes
unsigned long ultimoPiscaLed = 0;                                               // Marca o tempo do último pisca do LED
unsigned long ultimaTentativaWiFi = 0;                                          // Marca o tempo da última tentativa de Wi-Fi
unsigned long ultimaTentativaMQTT = 0;                                          // Marca o tempo da última tentativa de MQTT
bool estadoLed = false;                                                         // Guarda se o LED está aceso ou apagado

// Controle de debounce e clique longo                                          // Tratamento de ruído dos botões físicos
unsigned long ultimoDebounce = 0;                                               // Marca o tempo do último acionamento válido
const unsigned long TEMPO_DEBOUNCE = 200;                                       // Tempo mínimo entre cliques (200 ms)
unsigned long inicioPressPausar = 0;                                            // Marca quando o botão PAUSAR foi pressionado
bool segurandoPausar = false;                                                   // Indica se o botão PAUSAR está sendo segurado

// Protótipos usados pelo callback MQTT                                         // Declaração antecipada para compilação limpa
void atualizarBotoesTela(int ativo);                                            // Protótipo da função de redesenho dos botões
void atualizarPainelValores(float t, float h, bool erro);                       // Protótipo da atualização do card de valores
void plotarHistorico();                                                         // Protótipo da função de plotagem do gráfico
void obterHoraAtual(char* buffer);                                              // Protótipo da função que formata a hora atual

void publicarDadosMQTT(float t, float h, const char* horaStr) {                 // Publica leitura e bandas em formato JSON
  if (!mqtt.connected() || isnan(t) || isnan(h)) return;                        // Só envia se MQTT estiver ativo e valores válidos
  bool alerta = (t < bandaTempMin || t > bandaTempMax);                         // Verifica se a temperatura saiu da banda
  char json[160];                                                               // Buffer para montar o pacote JSON
  sprintf(json, "{\"temp\":%.1f,\"umid\":%.1f,\"min\":%.1f,\"max\":%.1f,\"hora\":\"%s\",\"alerta\":%s}", // Formato JSON
          t, h, bandaTempMin, bandaTempMax, horaStr, alerta ? "true" : "false"); // Preenche campos do JSON
  mqtt.publish(TOPIC_DADOS, json);                                              // Envia JSON para o tópico MQTT de dados
}                                                                               // Fim da função publicarDadosMQTT

void callbackMQTT(char* topic, byte* payload, unsigned int length) {            // Chamada quando chega comando do app MQTT
  String msg;                                                                   // String para montar o texto recebido
  for (unsigned int i = 0; i < length; i++) {                                   // Percorre todos os bytes da mensagem
    msg += (char)payload[i];                                                    // Converte cada byte em caractere
  }                                                                             // Fim da montagem da mensagem
  msg.trim();                                                                   // Remove espaços ou quebras de linha extras

  Serial.printf(">> Comando MQTT recebido [%s]: %s\n", topic, msg.c_str());     // Exibe o comando no Monitor Serial

  if (msg == "INICIAR") {                                                       // Se o app enviou INICIAR
    coletando = true;                                                           // Retoma a coleta de dados
    atualizarBotoesTela(1);                                                     // Destaca botão INICIAR no display
  } else if (msg == "PAUSAR") {                                                 // Se o app enviou PAUSAR
    coletando = false;                                                          // Pausa a coleta de dados
    atualizarBotoesTela(2);                                                     // Destaca botão PAUSAR no display
  } else if (msg == "RESET") {                                                  // Se o app enviou RESET
    totalPontos = 0;                                                            // Zera a contagem de pontos armazenados
    indiceAtual = 0;                                                            // Reinicia o índice do buffer circular
    plotarHistorico();                                                          // Limpa imediatamente o gráfico na tela
    atualizarBotoesTela(3);                                                     // Destaca botão RESET no display
  } else if (msg.startsWith("SET_MIN:")) {                                      // Se o app alterou a Banda Mínima
    float novoMin = msg.substring(8).toFloat();                                 // Converte o valor recebido para float
    if (novoMin >= TEMP_MIN && novoMin < bandaTempMax) {                        // Valida limite inferior e < MAX
      bandaTempMin = novoMin;                                                   // Atualiza Banda Mínima
      atualizarPainelValores(ultimaTemp, ultimaUmid, false);                    // Atualiza valores no topo do display
      plotarHistorico();                                                        // Move a linha tracejada verde
      char horaStr[9];                                                          // Buffer para hora atual
      obterHoraAtual(horaStr);                                                  // Obtém hora formatada
      publicarDadosMQTT(ultimaTemp, ultimaUmid, horaStr);                       // Confirma imediatamente o novo valor ao app
      Serial.printf(">> Nova Banda MIN via MQTT: %.1f C\n", bandaTempMin);      // Confirma no Monitor Serial
    }                                                                           // Fim da validação de MIN
  } else if (msg.startsWith("SET_MAX:")) {                                      // Se o app alterou a Banda Máxima
    float novoMax = msg.substring(8).toFloat();                                 // Converte o valor recebido para float
    if (novoMax <= TEMP_MAX && novoMax > bandaTempMin) {                        // Valida limite superior e > MIN
      bandaTempMax = novoMax;                                                   // Atualiza Banda Máxima
      atualizarPainelValores(ultimaTemp, ultimaUmid, false);                    // Atualiza valores no topo do display
      plotarHistorico();                                                        // Move a linha tracejada vermelha
      char horaStr[9];                                                          // Buffer para hora atual
      obterHoraAtual(horaStr);                                                  // Obtém hora formatada
      publicarDadosMQTT(ultimaTemp, ultimaUmid, horaStr);                       // Confirma imediatamente o novo valor ao app
      Serial.printf(">> Nova Banda MAX via MQTT: %.1f C\n", bandaTempMax);      // Confirma no Monitor Serial
    }                                                                           // Fim da validação de MAX
  }                                                                             // Fim da verificação de comandos
}                                                                               // Fim da função callbackMQTT

void gerenciarMQTT() {                                                          // Mantém a conexão MQTT ativa sem travar
  if (WiFi.status() != WL_CONNECTED) return;                                    // Só tenta MQTT se o Wi-Fi estiver conectado

  if (!mqtt.connected()) {                                                      // Se estiver desconectado do broker
    if (millis() - ultimaTentativaMQTT >= 5000) {                               // Tenta reconectar a cada 5 segundos
      ultimaTentativaMQTT = millis();                                           // Atualiza o temporizador de tentativa
      String clientId = "CHTempHum-" + String((uint32_t)ESP.getEfuseMac(), HEX); // Gera ID único com o MAC do ESP32-S3
      Serial.printf(">> Conectando ao broker MQTT %s...\n", MQTT_BROKER);       // Informa tentativa no Monitor Serial
      if (mqtt.connect(clientId.c_str())) {                                     // Tenta estabelecer conexão com o broker
        mqtt.subscribe(TOPIC_CMD);                                              // Se conectou, assina o tópico de comandos
        Serial.println(">> MQTT conectado e escutando comandos!");              // Log de sucesso no Monitor Serial
      } else {                                                                  // Se falhou ao conectar
        Serial.printf(">> Falha MQTT, rc=%d\n", mqtt.state());                  // Mostra código de erro no Serial
      }                                                                         // Fim do if/else mqtt.connect
    }                                                                           // Fim do temporizador de 5 s
  } else {                                                                      // Se já estiver conectado ao broker
    mqtt.loop();                                                                // Processa recebimento e keep-alive MQTT
  }                                                                             // Fim do if/else mqtt.connected
}                                                                               // Fim da função gerenciarMQTT

void gerenciarWiFiELed() {                                                      // Gerencia conexão Wi-Fi e LED indicador
  if (WiFi.status() == WL_CONNECTED) {                                          // Se estiver conectado à rede Wi-Fi
    if (!estadoLed) {                                                           // Se o LED ainda não estiver aceso
      estadoLed = true;                                                         // Atualiza o estado lógico do LED
      digitalWrite(LED_WIFI, HIGH);                                             // Mantém o LED da placa aceso fixo
    }                                                                           // Fim do bloco de acendimento fixo

    if (!wifiConfiguradoNTP) {                                                  // Se o NTP ainda não foi iniciado
      wifiConfiguradoNTP = true;                                                // Marca que o NTP já foi disparado
      configTime(GMT_OFFSET_SEC, DAYLIGHT_OFFSET_SEC, "pool.ntp.org", "a.ntp.br"); // Solicita hora real aos servidores NTP
      Serial.println(">> Wi-Fi conectado! Sincronizando hora real (NTP)...");   // Informa status no Monitor Serial
    }                                                                           // Fim da configuração NTP

    if (!ntpSincronizado) {                                                     // Enquanto a hora real não confirmar
      struct tm timeinfo;                                                       // Estrutura para armazenar data/hora
      if (getLocalTime(&timeinfo, 10)) {                                        // Tenta obter a hora sincronizada (10 ms)
        ntpSincronizado = true;                                                 // Marca relógio real como sincronizado
        Serial.println(">> Hora real NTP sincronizada!");                       // Informa sucesso no Monitor Serial
      }                                                                         // Fim da verificação getLocalTime
    }                                                                           // Fim do bloco !ntpSincronizado
  } else {                                                                      // Se não estiver conectado ao Wi-Fi
    wifiConfiguradoNTP = false;                                                 // Permite reconfigurar NTP ao reconectar

    if (millis() - ultimoPiscaLed >= 300) {                                     // A cada 300 ms
      ultimoPiscaLed = millis();                                                // Atualiza o temporizador do LED
      estadoLed = !estadoLed;                                                   // Inverte o estado atual do LED
      digitalWrite(LED_WIFI, estadoLed ? HIGH : LOW);                           // Pisca o LED indicando tentativa de conexão
    }                                                                           // Fim do pisca-pisca

    if (millis() - ultimaTentativaWiFi >= 10000) {                              // A cada 10 segundos sem conexão
      ultimaTentativaWiFi = millis();                                           // Atualiza o temporizador de reconexão
      Serial.printf(">> Tentando conectar ao Wi-Fi: %s...\n", WIFI_SSID);       // Mostra tentativa no Monitor Serial
      WiFi.disconnect();                                                        // Limpa estado anterior da interface Wi-Fi
      WiFi.begin(WIFI_SSID, WIFI_PASS);                                         // Tenta conectar novamente à rede
    }                                                                           // Fim do bloco de reconexão
  }                                                                             // Fim do if/else de Wi-Fi
}                                                                               // Fim da função gerenciarWiFiELed

void obterHoraAtual(char* buffer) {                                             // Formata a hora atual em "HH:MM:SS"
  struct tm timeinfo;                                                           // Estrutura de tempo da biblioteca time.h
  if (ntpSincronizado && getLocalTime(&timeinfo, 10)) {                         // Se tiver hora real via internet
    sprintf(buffer, "%02d:%02d:%02d", timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec); // Formata hora real NTP
  } else {                                                                      // Caso esteja sem internet
    unsigned long segTotal = (millis() / 1000) + (HORA_INICIAL * 3600UL) + (MIN_INICIAL * 60UL) + SEG_INICIAL; // Calcula segundos
    int h = (segTotal / 3600) % 24;                                             // Calcula horas (0-23)
    int m = (segTotal % 3600) / 60;                                             // Calcula minutos (0-59)
    int s = segTotal % 60;                                                      // Calcula segundos (0-59)
    sprintf(buffer, "%02d:%02d:%02d", h, m, s);                                 // Formata hora interna de contingência
  }                                                                             // Fim do if/else
}                                                                               // Fim da função obterHoraAtual

void desenharRelogioCabecalho() {                                               // Atualiza o relógio na barra superior
  char horaStr[9];                                                              // Buffer para armazenar "HH:MM:SS\0"
  obterHoraAtual(horaStr);                                                      // Obtém a hora atual formatada

  uint16_t corRelogio = ntpSincronizado ? ST77XX_YELLOW : COR_CINZA_CLARO;      // Amarelo se NTP ativo, cinza se interno

  tft.fillRect(216, 4, 98, 20, COR_AZUL_MARINHO);                               // Apaga o horário anterior na barra
  tft.setTextColor(corRelogio);                                                 // Define a cor do relógio
  tft.setTextSize(2);                                                           // Define o tamanho da fonte
  tft.setCursor(218, 7);                                                        // Posiciona o cursor no canto direito
  tft.print(horaStr);                                                           // Desenha a hora atual na tela
}                                                                               // Fim da função desenharRelogioCabecalho

void desenharBotao(int x, int y, int w, int h, uint16_t corFundo, uint16_t corBorda, const char* texto) { // Desenha um botão
  tft.fillRoundRect(x, y, w, h, 4, corFundo);                                   // Preenche o fundo arredondado do botão
  tft.drawRoundRect(x, y, w, h, 4, corBorda);                                   // Desenha a borda do botão

  tft.setTextColor(ST77XX_WHITE);                                               // Define o texto em branco
  tft.setTextSize(1);                                                           // Define fonte compacta (tamanho 1)
  int textX = x + (w - strlen(texto) * 6) / 2;                                  // Calcula centralização horizontal do texto
  int textY = y + (h - 8) / 2;                                                  // Calcula centralização vertical do texto
  tft.setCursor(textX, textY);                                                  // Posiciona o cursor no centro do botão
  tft.print(texto);                                                             // Escreve o rótulo do botão
}                                                                               // Fim da função desenharBotao

void atualizarBotoesTela(int ativo) {                                           // Redesenha os 3 botões conforme o modo
  if (modoMenu == 0) {                                                          // Se estiver no modo monitoramento normal
    desenharBotao(BTN_INICIAR_X, BTN_Y, BTN_W, BTN_H,                           // Desenha o botão INICIAR
                  (ativo == 1) ? ST77XX_GREEN : COR_VERDE_ESCURO,               // Destaca em verde claro se ativo
                  ST77XX_GREEN, "INICIAR (38)");                                // Borda verde e rótulo com pino

    desenharBotao(BTN_PAUSAR_X, BTN_Y, BTN_W, BTN_H,                            // Desenha o botão PAUSAR
                  (ativo == 2) ? ST77XX_YELLOW : ST77XX_ORANGE,                 // Destaca em amarelo se pausado
                  ST77XX_YELLOW, "PAUSAR (39)");                                // Borda amarela e rótulo com pino

    desenharBotao(BTN_RESET_X, BTN_Y, BTN_W, BTN_H,                             // Desenha o botão RESET
                  (ativo == 3) ? ST77XX_RED : COR_MARROM,                       // Destaca em vermelho se resetado
                  ST77XX_RED, "RESET (40)");                                    // Borda vermelha e rótulo com pino
  } else {                                                                      // Se estiver no modo de ajuste de banda
    desenharBotao(BTN_INICIAR_X, BTN_Y, BTN_W, BTN_H,                           // Desenha o botão +0.5C
                  COR_VERDE_ESCURO, ST77XX_GREEN, "+0.5C (38)");                // Fundo verde escuro e rótulo

    desenharBotao(BTN_PAUSAR_X, BTN_Y, BTN_W, BTN_H,                            // Desenha o botão -0.5C
                  COR_AZUL_MARINHO, ST77XX_CYAN, "-0.5C (39)");                 // Fundo azul marinho e rótulo

    desenharBotao(BTN_RESET_X, BTN_Y, BTN_W, BTN_H,                             // Desenha o botão OK/PROX
                  COR_VERDE_ESCURO, ST77XX_YELLOW, "OK/PROX (40)");             // Fundo verde escuro e borda amarela
  }                                                                             // Fim do if/else de modoMenu
}                                                                               // Fim da função atualizarBotoesTela

void desenharLinhaTracejadaHorizontal(int x, int y, int w, uint16_t cor) {      // Desenha linha horizontal tracejada
  for (int i = 0; i < w; i += 6) {                                              // Avança de 6 em 6 pixels
    int comp = min(3, w - i);                                                   // Cada traço tem 3 pixels (sem passar da borda)
    tft.drawFastHLine(x + i, y, comp, cor);                                     // Desenha um pequeno traço horizontal
  }                                                                             // Fim do laço for
}                                                                               // Fim da função desenharLinhaTracejadaHorizontal

void desenharEixosGrafico() {                                                   // Desenha fundo, grade, bandas e escalas
  tft.fillRect(GRAPH_X, GRAPH_Y, GRAPH_W, GRAPH_H, ST77XX_BLACK);               // Limpa a área interna do gráfico

  for (int i = 1; i < 4; i++) {                                                 // Desenha 3 linhas horizontais de grade
    int gy = GRAPH_Y + (GRAPH_H * i) / 4;                                       // Calcula posição Y da linha de grade
    tft.drawFastHLine(GRAPH_X, gy, GRAPH_W, COR_CINZA_GRADE);                   // Traça linha horizontal sutil
  }                                                                             // Fim do laço das linhas horizontais
  for (int i = 1; i < 5; i++) {                                                 // Desenha 4 linhas verticais de grade
    int gx = GRAPH_X + (GRAPH_W * i) / 5;                                       // Calcula posição X da linha de grade
    tft.drawFastVLine(gx, GRAPH_Y, GRAPH_H, COR_CINZA_GRADE);                   // Traça linha vertical sutil
  }                                                                             // Fim do laço das linhas verticais

  float tMinPlot = constrain(bandaTempMin, TEMP_MIN, TEMP_MAX);                 // Limita Banda MIN à escala visível
  float tMaxPlot = constrain(bandaTempMax, TEMP_MIN, TEMP_MAX);                 // Limita Banda MAX à escala visível
  int yMin = GRAPH_Y + GRAPH_H - 3 - (int)((tMinPlot - TEMP_MIN) * (GRAPH_H - 5) / (TEMP_MAX - TEMP_MIN)); // Y da Banda MIN
  int yMax = GRAPH_Y + GRAPH_H - 3 - (int)((tMaxPlot - TEMP_MIN) * (GRAPH_H - 5) / (TEMP_MAX - TEMP_MIN)); // Y da Banda MAX

  desenharLinhaTracejadaHorizontal(GRAPH_X + 1, yMin, GRAPH_W - 2, ST77XX_GREEN); // Tracejado verde da Banda MIN
  desenharLinhaTracejadaHorizontal(GRAPH_X + 1, yMax, GRAPH_W - 2, ST77XX_RED);   // Tracejado vermelho da Banda MAX

  tft.drawRect(GRAPH_X, GRAPH_Y, GRAPH_W, GRAPH_H, ST77XX_WHITE);               // Desenha moldura branca do gráfico

  tft.setTextColor(ST77XX_ORANGE);                                              // Define cor laranja para escala °C
  tft.setTextSize(1);                                                           // Define tamanho de fonte pequeno
  tft.setCursor(4, GRAPH_Y);                    tft.print("45C");               // Rótulo superior esquerdo (45°C)
  tft.setCursor(4, GRAPH_Y + GRAPH_H / 2 - 4);  tft.print("30C");               // Rótulo central esquerdo (30°C)
  tft.setCursor(4, GRAPH_Y + GRAPH_H - 8);      tft.print("15C");               // Rótulo inferior esquerdo (15°C)

  tft.setTextColor(ST77XX_CYAN);                                                // Define cor ciano para escala %
  tft.setCursor(GRAPH_X + GRAPH_W + 3, GRAPH_Y);                   tft.print("100%"); // Rótulo superior direito (100%)
  tft.setCursor(GRAPH_X + GRAPH_W + 3, GRAPH_Y + GRAPH_H / 2 - 4); tft.print("60%");  // Rótulo central direito (60%)
  tft.setCursor(GRAPH_X + GRAPH_W + 3, GRAPH_Y + GRAPH_H - 8);     tft.print("20%");  // Rótulo inferior direito (20%)
}                                                                               // Fim da função desenharEixosGrafico

void atualizarRotulosTempo() {                                                  // Atualiza horários inicial e final no eixo X
  tft.fillRect(GRAPH_X, GRAPH_Y + GRAPH_H + 2, GRAPH_W, 10, ST77XX_BLACK);      // Apaga rótulos de tempo anteriores
  if (totalPontos == 0) return;                                                 // Se não houver pontos, sai da função

  int idxInicio = (indiceAtual - totalPontos + MAX_PONTOS) % MAX_PONTOS;        // Índice do ponto mais antigo no buffer
  int idxFim    = (indiceAtual - 1 + MAX_PONTOS) % MAX_PONTOS;                  // Índice do ponto mais recente no buffer

  tft.setTextColor(COR_CINZA_CLARO);                                            // Cor cinza claro para os horários
  tft.setTextSize(1);                                                           // Fonte tamanho 1
  tft.setCursor(GRAPH_X, GRAPH_Y + GRAPH_H + 3);                                // Posiciona à esquerda sob o gráfico
  tft.print(histHora[idxInicio]);                                               // Exibe hora do primeiro ponto

  tft.setCursor(GRAPH_X + GRAPH_W - 48, GRAPH_Y + GRAPH_H + 3);                 // Posiciona à direita sob o gráfico
  tft.print(histHora[idxFim]);                                                  // Exibe hora do último ponto
}                                                                               // Fim da função atualizarRotulosTempo

void atualizarLegendaBanda() {                                                  // Desenha legenda abaixo dos horários
  tft.fillRect(10, GRAPH_Y + GRAPH_H + 12, 300, 9, ST77XX_BLACK);               // Limpa faixa da legenda
  tft.setTextSize(1);                                                           // Fonte tamanho 1

  tft.setTextColor(ST77XX_ORANGE);                                              // Cor da curva de temperatura
  tft.setCursor(16, GRAPH_Y + GRAPH_H + 12);                                    // Posição da legenda de temperatura
  tft.print("-Temp");                                                           // Texto "-Temp"

  tft.setTextColor(ST77XX_CYAN);                                                // Cor da curva de umidade
  tft.setCursor(62, GRAPH_Y + GRAPH_H + 12);                                    // Posição da legenda de umidade
  tft.print("-Umid");                                                           // Texto "-Umid"

  tft.setTextColor(COR_CINZA_CLARO);                                            // Cor da dica de uso
  tft.setCursor(124, GRAPH_Y + GRAPH_H + 12);                                   // Posição da dica
  tft.print("Segure (39): Ajustar Bandas");                                     // Orienta como entrar no ajuste
}                                                                               // Fim da função atualizarLegendaBanda

void atualizarPainelValores(float t, float h, bool erro) {                      // Atualiza T atual, U atual e Bandas
  bool foraDaBanda = (!erro && !isnan(t) && (t < bandaTempMin || t > bandaTempMax)); // Testa se T saiu da banda

  if (modoMenu == 1) {                                                          // Se estiver ajustando Banda MIN
    tft.fillRect(8, 32, 304, 38, COR_AZUL_MARINHO);                             // Fundo azul marinho
    tft.drawRoundRect(8, 32, 304, 38, 4, ST77XX_YELLOW);                        // Borda amarela de destaque
    tft.setTextColor(ST77XX_YELLOW);                                            // Texto amarelo
    tft.setTextSize(2);                                                         // Fonte grande
    tft.setCursor(22, 43);                                                      // Centraliza verticalmente
    tft.printf("AJUSTE MIN: %.1f C", bandaTempMin);                             // Exibe valor da Banda MIN
    return;                                                                     // Sai da função
  }                                                                             // Fim do bloco modoMenu == 1

  if (modoMenu == 2) {                                                          // Se estiver ajustando Banda MAX
    tft.fillRect(8, 32, 304, 38, COR_AZUL_MARINHO);                             // Fundo azul marinho
    tft.drawRoundRect(8, 32, 304, 38, 4, ST77XX_YELLOW);                        // Borda amarela de destaque
    tft.setTextColor(ST77XX_YELLOW);                                            // Texto amarelo
    tft.setTextSize(2);                                                         // Fonte grande
    tft.setCursor(22, 43);                                                      // Centraliza verticalmente
    tft.printf("AJUSTE MAX: %.1f C", bandaTempMax);                             // Exibe valor da Banda MAX
    return;                                                                     // Sai da função
  }                                                                             // Fim do bloco modoMenu == 2

  uint16_t corFundo = foraDaBanda ? COR_VERMELHO_ESC : COR_CINZA_ESCURO;        // Fundo vermelho se fora da banda
  uint16_t corBorda = foraDaBanda ? ST77XX_RED : ST77XX_CYAN;                   // Borda vermelha se fora da banda

  tft.fillRect(8, 32, 304, 38, corFundo);                                       // Preenche card superior de valores
  tft.drawRoundRect(8, 32, 304, 38, 4, corBorda);                               // Desenha borda do card superior

  tft.setTextSize(2);                                                           // Fonte grande para T e U atuais
  if (erro) {                                                                   // Se houve erro de leitura no DHT11
    tft.setTextColor(ST77XX_RED);                                               // Cor vermelha para erro
    tft.setCursor(28, 37);                                                      // Posição da mensagem de erro
    tft.print("Erro leitura DHT11");                                            // Exibe aviso de erro
  } else if (isnan(t)) {                                                        // Se ainda não houve primeira leitura
    tft.setTextColor(ST77XX_WHITE);                                             // Texto branco
    tft.setTextSize(1);                                                         // Fonte pequena
    tft.setCursor(98, 40);                                                      // Posição centralizada
    tft.print("Aguardando sensor...");                                          // Mensagem de espera
  } else {                                                                      // Se há leitura válida de T e U
    tft.setTextColor(foraDaBanda ? ST77XX_RED : ST77XX_ORANGE);                 // Vermelho se alerta, laranja se normal
    tft.setCursor(18, 36);                                                      // Posição da temperatura atual
    if (foraDaBanda) {                                                          // Se estiver fora da banda
      tft.printf("T:%4.1fC!", t);                                               // Mostra temperatura com '!' de alerta
    } else {                                                                    // Se estiver dentro da banda
      tft.printf("T:%4.1fC", t);                                                // Mostra temperatura atual normalmente
    }                                                                           // Fim do if/else foraDaBanda

    tft.setTextColor(ST77XX_CYAN);                                              // Cor ciano para umidade atual
    tft.setCursor(172, 36);                                                     // Posição da umidade atual
    tft.printf("U:%4.1f%%", h);                                                 // Mostra umidade atual em %
  }                                                                             // Fim do bloco de valores atuais

  tft.setTextSize(1);                                                           // Fonte pequena para linha das bandas
  tft.setTextColor(ST77XX_GREEN);                                               // Verde para banda mínima
  tft.setCursor(18, 57);                                                        // Posição da banda mínima
  tft.printf("Banda Min: %4.1f C", bandaTempMin);                               // Exibe valor da banda mínima

  tft.setTextColor(ST77XX_RED);                                                 // Vermelho para banda máxima
  tft.setCursor(172, 57);                                                       // Posição da banda máxima
  tft.printf("Banda Max: %4.1f C", bandaTempMax);                               // Exibe valor da banda máxima
}                                                                               // Fim da função atualizarPainelValores

void plotarHistorico() {                                                        // Plota curvas de temperatura e umidade
  desenharEixosGrafico();                                                       // Redesenha grade e linhas de banda

  if (totalPontos == 0) {                                                       // Se o buffer estiver vazio
    atualizarRotulosTempo();                                                    // Limpa os rótulos de tempo
    return;                                                                     // Sai da função
  }                                                                             // Fim da verificação

  int prevX = 0, prevTY = 0, prevHY = 0;                                        // Guarda coordenadas do ponto anterior

  for (int i = 0; i < totalPontos; i++) {                                       // Percorre todos os pontos armazenados
    int idx = (indiceAtual - totalPontos + i + MAX_PONTOS) % MAX_PONTOS;        // Calcula índice real no buffer circular

    float t = constrain(histTemp[idx], TEMP_MIN, TEMP_MAX);                     // Garante temperatura dentro da escala
    float h = constrain(histHum[idx],  HUM_MIN,  HUM_MAX);                      // Garante umidade dentro da escala

    int px = (totalPontos == 1)                                                 // Calcula posição horizontal (tempo)
               ? (GRAPH_X + 2)                                                  // Primeiro ponto fica na borda esquerda
               : (GRAPH_X + 2 + (i * (GRAPH_W - 5)) / (MAX_PONTOS - 1));        // Distribui proporcionalmente no eixo X

    int ty = GRAPH_Y + GRAPH_H - 3 - (int)((t - TEMP_MIN) * (GRAPH_H - 5) / (TEMP_MAX - TEMP_MIN)); // Y da temperatura
    int hy = GRAPH_Y + GRAPH_H - 3 - (int)((h - HUM_MIN)  * (GRAPH_H - 5) / (HUM_MAX  - HUM_MIN));  // Y da umidade

    if (i > 0) {                                                                // A partir do segundo ponto
      tft.drawLine(prevX, prevTY, px, ty, ST77XX_ORANGE);                       // Liga os pontos de temperatura (laranja)
      tft.drawLine(prevX, prevHY, px, hy, ST77XX_CYAN);                         // Liga os pontos de umidade (ciano)
    }                                                                           // Fim do desenho das linhas

    if (i == totalPontos - 1) {                                                 // Se for o ponto mais recente
      tft.fillCircle(px, ty, 3, ST77XX_ORANGE);                                 // Destaca ponto atual de temperatura
      tft.fillCircle(px, hy, 3, ST77XX_CYAN);                                   // Destaca ponto atual de umidade
    }                                                                           // Fim do destaque

    prevX  = px;                                                                // Salva X atual para próxima linha
    prevTY = ty;                                                                // Salva Y de temperatura atual
    prevHY = hy;                                                                // Salva Y de umidade atual
  }                                                                             // Fim do laço for

  atualizarRotulosTempo();                                                      // Atualiza horas no rodapé do gráfico
}                                                                               // Fim da função plotarHistorico

void desenharInterface() {                                                      // Monta todos os elementos fixos da tela
  tft.fillScreen(ST77XX_BLACK);                                                 // Limpa a tela inteira em preto
  tft.drawRect(0, 0, SCREEN_W, SCREEN_H, ST77XX_WHITE);                         // Desenha borda branca externa (320x240)

  tft.fillRect(1, 1, SCREEN_W - 2, 28, COR_AZUL_MARINHO);                       // Desenha barra de título azul marinho
  tft.setTextColor(ST77XX_WHITE);                                               // Cor branca para o título
  tft.setTextSize(2);                                                           // Fonte tamanho 2
  tft.setCursor(10, 7);                                                         // Posiciona à esquerda na barra
  tft.print("CHTempHum V01");                                                   // Escreve o nome do projeto

  desenharRelogioCabecalho();                                                   // Desenha o relógio à direita
  atualizarPainelValores(ultimaTemp, ultimaUmid, false);                        // Desenha o card de valores e bandas
  desenharEixosGrafico();                                                       // Desenha a área do gráfico
  atualizarLegendaBanda();                                                      // Desenha a legenda abaixo do gráfico
  atualizarBotoesTela(coletando ? 1 : 2);                                       // Desenha os 3 botões menores
}                                                                               // Fim da função desenharInterface

void verificarBotoesFisicos() {                                                 // Lê e processa os 3 botões físicos
  if (modoMenu == 0) {                                                          // Verifica clique longo apenas no modo normal
    if (digitalRead(BTN_PIN_PAUSAR) == LOW) {                                   // Se botão PAUSAR (GPIO 39) está apertado
      if (!segurandoPausar) {                                                   // Se acabou de ser pressionado
        segurandoPausar = true;                                                 // Marca que está segurando
        inicioPressPausar = millis();                                           // Registra o instante inicial
      } else if (millis() - inicioPressPausar >= 1500) {                        // Se segurou por 1,5 segundo ou mais
        segurandoPausar = false;                                                // Reseta controle de segurar
        ultimoDebounce = millis();                                              // Atualiza tempo de debounce
        modoMenu = 1;                                                           // Entra no modo ajuste de Banda MIN
        atualizarPainelValores(ultimaTemp, ultimaUmid, false);                  // Atualiza card para mostrar ajuste MIN
        atualizarBotoesTela(0);                                                 // Atualiza rótulos dos botões (+, -, OK)
        Serial.println(">> Modo Ajuste: Banda MIN");                            // Informa no Monitor Serial
        return;                                                                 // Sai da função para não disparar clique curto
      }                                                                         // Fim da verificação de 1.5s
    } else {                                                                    // Se botão PAUSAR não está apertado
      if (segurandoPausar) {                                                    // Se acabou de ser solto antes de 1.5s
        segurandoPausar = false;                                                // Reseta controle de segurar
        if (millis() - ultimoDebounce >= TEMPO_DEBOUNCE) {                      // Respeita o tempo de debounce
          ultimoDebounce = millis();                                            // Atualiza tempo de debounce
          coletando = false;                                                    // Pausa a coleta de dados
          atualizarBotoesTela(2);                                               // Destaca botão PAUSAR
          Serial.println(">> Coleta PAUSADA (GPIO 39)");                        // Informa no Monitor Serial
        }                                                                       // Fim do debounce
      }                                                                         // Fim do clique curto
    }                                                                           // Fim do if/else BTN_PIN_PAUSAR
  }                                                                             // Fim do bloco modoMenu == 0

  if (millis() - ultimoDebounce < TEMPO_DEBOUNCE) return;                       // Aguarda tempo mínimo entre cliques

  if (modoMenu == 0) {                                                          // Ações no modo monitoramento normal
    if (digitalRead(BTN_PIN_INICIAR) == LOW) {                                  // Se botão INICIAR (GPIO 38) foi apertado
      ultimoDebounce = millis();                                                // Atualiza debounce
      coletando = true;                                                         // Retoma a coleta de dados
      atualizarBotoesTela(1);                                                   // Destaca botão INICIAR
      Serial.println(">> Coleta INICIADA (GPIO 38)");                           // Informa no Monitor Serial
    }                                                                           // Fim do botão INICIAR
    else if (digitalRead(BTN_PIN_RESET) == LOW) {                               // Se botão RESET (GPIO 40) foi apertado
      ultimoDebounce = millis();                                                // Atualiza debounce
      totalPontos = 0;                                                          // Zera quantidade de pontos
      indiceAtual = 0;                                                          // Reinicia índice do buffer
      plotarHistorico();                                                        // Limpa o gráfico na tela
      atualizarBotoesTela(3);                                                   // Destaca botão RESET
      Serial.println(">> Grafico RESETADO (GPIO 40)");                          // Informa no Monitor Serial
    }                                                                           // Fim do botão RESET
  } else {                                                                      // Ações no modo ajuste de banda (1 ou 2)
    if (digitalRead(BTN_PIN_INICIAR) == LOW) {                                  // Botão 38 aumenta em +0.5 °C
      ultimoDebounce = millis();                                                // Atualiza debounce
      if (modoMenu == 1 && bandaTempMin + 0.5 < bandaTempMax) bandaTempMin += 0.5; // Sobe MIN sem passar de MAX
      if (modoMenu == 2 && bandaTempMax + 0.5 <= TEMP_MAX)    bandaTempMax += 0.5; // Sobe MAX até o limite da escala
      atualizarPainelValores(ultimaTemp, ultimaUmid, false);                    // Atualiza valor exibido no card
      plotarHistorico();                                                        // Move a linha tracejada no gráfico
    }                                                                           // Fim do incremento
    else if (digitalRead(BTN_PIN_PAUSAR) == LOW) {                              // Botão 39 diminui em -0.5 °C
      ultimoDebounce = millis();                                                // Atualiza debounce
      if (modoMenu == 1 && bandaTempMin - 0.5 >= TEMP_MIN)    bandaTempMin -= 0.5; // Desce MIN até o limite da escala
      if (modoMenu == 2 && bandaTempMax - 0.5 > bandaTempMin) bandaTempMax -= 0.5; // Desce MAX sem passar de MIN
      atualizarPainelValores(ultimaTemp, ultimaUmid, false);                    // Atualiza valor exibido no card
      plotarHistorico();                                                        // Move a linha tracejada no gráfico
    }                                                                           // Fim do decremento
    else if (digitalRead(BTN_PIN_RESET) == LOW) {                               // Botão 40 confirma e avança
      ultimoDebounce = millis();                                                // Atualiza debounce
      modoMenu++;                                                               // Passa para o próximo passo (MIN->MAX->Normal)
      if (modoMenu > 2) {                                                       // Se já concluiu o ajuste de MAX
        modoMenu = 0;                                                           // Volta para o monitoramento normal
        char horaStr[9];                                                        // Buffer para hora atual
        obterHoraAtual(horaStr);                                                // Obtém hora formatada
        publicarDadosMQTT(ultimaTemp, ultimaUmid, horaStr);                     // Envia a nova banda ao app MQTT
        Serial.printf(">> Banda salva: Min=%.1fC | Max=%.1fC\n", bandaTempMin, bandaTempMax); // Log da banda
      }                                                                         // Fim do retorno ao modo normal
      atualizarPainelValores(ultimaTemp, ultimaUmid, false);                    // Redesenha card superior
      atualizarBotoesTela(coletando ? 1 : 2);                                   // Restaura rótulos normais dos botões
      plotarHistorico();                                                        // Redesenha gráfico atualizado
    }                                                                           // Fim da confirmação
  }                                                                             // Fim do if/else modoMenu
}                                                                               // Fim da função verificarBotoesFisicos

void setup() {                                                                  // Executado uma única vez ao ligar o ESP32
  Serial.begin(115200);                                                         // Inicia comunicação serial a 115200 baud

  pinMode(LED_WIFI, OUTPUT);                                                    // Configura pino do LED interno como saída
  digitalWrite(LED_WIFI, LOW);                                                  // Inicia com o LED apagado

  pinMode(BTN_PIN_INICIAR, INPUT_PULLUP);                                       // Configura botão INICIAR com pull-up interno
  pinMode(BTN_PIN_PAUSAR,  INPUT_PULLUP);                                       // Configura botão PAUSAR com pull-up interno
  pinMode(BTN_PIN_RESET,   INPUT_PULLUP);                                       // Configura botão RESET com pull-up interno

  pinMode(TFT_RST, OUTPUT);                                                     // Configura pino RST do display como saída
  digitalWrite(TFT_RST, HIGH);                                                  // Garante nível alto inicial
  delay(20);                                                                    // Aguarda 20 ms
  digitalWrite(TFT_RST, LOW);                                                   // Pulso baixo para reset físico do display
  delay(50);                                                                    // Mantém reset por 50 ms
  digitalWrite(TFT_RST, HIGH);                                                  // Libera o display do reset
  delay(120);                                                                   // Aguarda estabilização interna do ST7789

  SPI.begin(TFT_SCLK, -1, TFT_MOSI, TFT_CS);                                    // Inicia barramento SPI (sem MISO)
  tft.init(240, 320);                                                           // Inicializa controlador ST7789 (240x320)
  tft.setSPISpeed(20000000);                                                    // Define clock SPI em 20 MHz (estável)
  tft.setRotation(ROTACAO);                                                     // Aplica orientação paisagem (320x240)

  WiFi.mode(WIFI_STA);                                                          // Configura Wi-Fi no modo estação (cliente)
  WiFi.begin(WIFI_SSID, WIFI_PASS);                                             // Inicia conexão com a rede em segundo plano
  ultimaTentativaWiFi = millis();                                               // Registra momento da primeira tentativa

  mqtt.setServer(MQTT_BROKER, MQTT_PORT);                                       // Configura servidor e porta do broker MQTT
  mqtt.setCallback(callbackMQTT);                                               // Define função que trata comandos recebidos

  dht.begin();                                                                  // Inicializa o sensor DHT11
  desenharInterface();                                                          // Desenha a interface inicial na tela

  Serial.println("CHTempHum V01 + MQTT pronto!");                               // Mensagem de inicialização no Serial
}                                                                               // Fim da função setup

void loop() {                                                                   // Laço principal executado continuamente
  static unsigned long tempoLeitura = 0;                                        // Controla intervalo de leitura do DHT11
  static unsigned long tempoRelogio = 0;                                        // Controla atualização do relógio (1 s)

  gerenciarWiFiELed();                                                          // Mantém tentativa de Wi-Fi e pisca/acende LED
  gerenciarMQTT();                                                              // Mantém conexão MQTT e escuta comandos
  verificarBotoesFisicos();                                                     // Verifica acionamento dos 3 botões

  if (millis() - tempoRelogio >= 1000) {                                        // A cada 1 segundo
    tempoRelogio = millis();                                                    // Atualiza temporizador do relógio
    desenharRelogioCabecalho();                                                 // Atualiza hora real na barra de título
  }                                                                             // Fim da atualização do relógio

  if (coletando && (millis() - tempoLeitura >= 2000)) {                         // Se coletando, lê o DHT11 a cada 2 s
    tempoLeitura = millis();                                                    // Atualiza temporizador da leitura

    float h = dht.readHumidity();                                               // Lê umidade atual do sensor (%)
    float t = dht.readTemperature();                                            // Lê temperatura atual do sensor (°C)

    if (isnan(h) || isnan(t)) {                                                 // Se a leitura falhou (retornou NaN)
      atualizarPainelValores(0, 0, true);                                       // Mostra aviso de erro no painel superior
      Serial.println("Falha ao ler do sensor DHT11!");                          // Registra erro no Monitor Serial
      return;                                                                   // Pula o restante do ciclo atual
    }                                                                           // Fim da verificação de erro

    ultimaTemp = t;                                                             // Salva temperatura atual válida
    ultimaUmid = h;                                                             // Salva umidade atual válida

    char horaStr[9];                                                            // Buffer para hora da medição
    obterHoraAtual(horaStr);                                                    // Obtém hora atual formatada

    atualizarPainelValores(t, h, false);                                        // Atualiza T e U em tempo real no mostrador

    histTemp[indiceAtual] = t;                                                  // Grava temperatura no buffer circular
    histHum[indiceAtual]  = h;                                                  // Grava umidade no buffer circular
    strcpy(histHora[indiceAtual], horaStr);                                     // Grava horário no buffer circular

    indiceAtual = (indiceAtual + 1) % MAX_PONTOS;                               // Avança índice circularmente (0 a 59)
    if (totalPontos < MAX_PONTOS) totalPontos++;                                // Incrementa total até encher o buffer

    plotarHistorico();                                                          // Redesenha o gráfico com o novo ponto
    publicarDadosMQTT(t, h, horaStr);                                           // Publica leituras e bandas via MQTT

    Serial.printf("[%s] Temp: %.1f C | Umidade: %.1f %% | Banda: [%.1f - %.1f]\n", // Imprime resumo no Monitor Serial
                  horaStr, t, h, bandaTempMin, bandaTempMax);                   // Argumentos formatados do Serial.printf
  }                                                                             // Fim do bloco de leitura a cada 2 s
}                                                                               // Fim da função loop

