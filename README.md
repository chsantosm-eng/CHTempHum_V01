CHTempHum_V01
<img width="1447" height="862" alt="image" src="https://github.com/user-attachments/assets/c517b9b5-4c57-48ce-8b61-f1227f9a4460" />

Controle de temperatura com, ESP#@ S3 e Display de 2,8" mostranto grafico (comportamento) em relação ao tempo.

1. Display TFT 2.8" V1.1 (ST7789) — Lado Esquerdo da Placa
Pino no Display TFT	Pino no ESP32-S3	Função
VCC	3.3V	Alimentação do display
GND	GND	Terra comum
CS	GPIO 10	Chip Select (SPI)
RESET / RST	GPIO 14	Reset físico do controlador ST7789
DC / A0	GPIO 9	Data / Command
SDI / MOSI	GPIO 11	Dados SPI (ESP32 → Display)
SCK / CLK	GPIO 12	Clock SPI
LED / BL	3.3V	Luz de fundo (Backlight)
SDO / MISO	Não conectado	Não utilizado pelo código (-1)

2. Sensor de Temperatura e Umidade (DHT11)
Pino no DHT11	Pino no ESP32-S3	Função
VCC / +	3.3V	Alimentação do sensor
DATA / S / OUT	GPIO 4	Sinal digital de leitura
GND / -	GND	Terra comum

Botão / Função   Pino no ESP32-S3    Outro terminal do botão  Função no modo Ajuste de Banda*
INICIAR                 GPIO 38                     GND                                       + 0,5 °C
PAUSAR                GPIO 39                     GND                                       - 0,5 °C (segurar 1,5 s para entrar)
RESET                    GPIO 40                     GND                                       OK / PRÓXIMO

*Para entrar no modo de ajuste de banda, segure o botão PAUSAR (GPIO 39) por 1,5 segundo.

4. LED Indicador de Wi-Fi
	• Usa o LED interno da própria placa ESP32-S3 (LED_BUILTIN / GPIO 2, conforme definido no código):
		○ Piscando (300 ms): tentando conectar à rede Sueli.
		○ Aceso fixo: conectado à internet e sincronizando a hora real via NTP.

Dicas rápidas de montagem
	• Terra comum (GND): todos os GND (Display, DHT11 e os 3 botões) devem estar ligados juntos ao GND do ESP32-S3.
	• Jumpers do display: mantenha os fios de SCK (12), MOSI (11), CS (10) e DC (9) o mais curtos possível na protoboard para evitar interferência no sinal SPI (20 MHz).
