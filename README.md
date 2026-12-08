# Sistema de riego automático — ESP32-C3 (C + assembler RISC-V)

Proyecto 17 de Organización de las Computadoras. Un ESP32-C3 SuperMini lee un sensor de
humedad de suelo (YL-38) y un sensor de nivel de agua, decide si corresponde regar y lo
informa por terminal a la PC.

| Estado | Condición |
| --- | --- |
| `REPOSO` | Suelo húmedo (sin importar el agua) |
| `REGANDO` | Suelo seco y hay agua |
| `ALERTA` | Suelo seco y **no** hay agua: se requiere riego pero no se puede regar |

Al arrancar informa el estado inicial; después muestrea cada 3 s, informa cada lectura y
avisa cada cambio de estado con una línea `[TRANSICION]`. La alerta se repite cada 15 s.

## Conexiones

| Sensor | Pin del sensor | ESP32-C3 |
| --- | --- | --- |
| YL-38 | VCC / GND / AO | 3V3 / GND / GPIO0 (ADC1_CH0) |
| Water sensor | + / − / S | 3V3 / GND / GPIO1 (ADC1_CH1) |

La PC se conecta por el USB nativo de la placa (periférico USB-Serial/JTAG).

## Estructura

| Archivo | Lenguaje | Contenido |
| --- | --- | --- |
| `main/main.c` | C | Inicialización del ADC, temporización (FreeRTOS), máquina de estados y armado de mensajes |
| `main/logica.S` | ASM | `promedio_muestras` (8 lecturas, división con `srli`), `evaluar_umbral` (histéresis), `decidir_estado` |
| `main/adc.S` | ASM | `adc_leer`: lectura de un canal llamando al driver `adc_oneshot_read` |
| `main/uart.S` | ASM | `uart_send` / `uart_puts`: envío a la PC escribiendo directo en los registros del USB-Serial/JTAG |
| `main/riego.h` | C / ASM | Constantes compartidas y prototipos |
| `pruebas/main_pruebas.c` | C | Pruebas de cada función en assembler (no se compila por defecto) |

## Compilar y flashear

Requiere [ESP-IDF](https://docs.espressif.com/projects/esp-idf/) (probado con v6.2).

```bash
source ~/esp/esp-idf/export.sh
idf.py build
idf.py -p /dev/ttyACM0 flash monitor
```

Los umbrales de los sensores (`SUELO_*` y `AGUA_*` en `main/main.c`) son valores iniciales:
hay que calibrarlos con las lecturas de cada placa.
