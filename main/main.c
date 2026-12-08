/* =============================================================================
 * main.c — Proyecto 17: Sistema de riego automatico (ESP32-C3)
 *
 * C se encarga de:   inicializar el ADC (driver de ESP-IDF), la temporizacion
 *                    (FreeRTOS), la maquina de estados y el armado de los
 *                    mensajes (snprintf).
 * ASM se encarga de: leer el ADC (adc.S); promediar, aplicar la histeresis y
 *                    decidir el estado (logica.S); y enviar los mensajes a la
 *                    PC por registros (uart.S).
 *
 * Funcionamiento:
 *   1. Al arrancar: lectura inicial de los dos sensores y reporte del estado
 *      de partida (humedad del suelo, disponibilidad de agua y estado).
 *   2. Cada 3 s: nueva lectura, decision combinada de los dos sensores y
 *      reporte. Cada cambio de estado se avisa con una linea [TRANSICION];
 *      mientras dure la alerta, el aviso se repite cada 15 s.
 *
 * Las pruebas de cada funcion en asm quedaron en pruebas/main_pruebas.c.
 * ============================================================================= */
#include <stdio.h>                  /* snprintf */
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_err.h"
#include "esp_adc/adc_oneshot.h"
#include "riego.h"


 /* YL-38: cuanto mas seca la tierra, MAYOR el valor (0..4095).
 * Water sensor: cuanto mas sumergido, MAYOR el valor.
 * Cada sensor usa dos umbrales (histeresis) para no oscilar en el limite. */
#define SUELO_SECO_SOBRE      2800  // > 2800 -> suelo SECO   
#define SUELO_HUMEDO_BAJO     2400  // < 2400 -> suelo HUMEDO 
#define AGUA_HAY_SOBRE        1000  // > 1000 -> CON agua     
#define AGUA_NO_HAY_BAJO       600  // <  600 -> SIN agua     

// Temporizacion 
#define PERIODO_MS            3000  // muestrear e informar cada 3 s         
#define CICLOS_RECORDATORIO      5  // repetir la alerta cada 5 ciclos (15 s) 

#define ADC_MAX               4095  // fondo de escala del ADC (12 bits)   

static const char *const DESC_ESTADO[] = {
    [ESTADO_REPOSO]  = "HUMEDAD ADECUADA, EN REPOSO",
    [ESTADO_REGANDO] = "REGANDO (riego en curso)",
    [ESTADO_ALERTA]  = "ALERTA: se requiere riego pero no hay agua disponible",
};

/* Aca se arma cada mensaje con snprintf antes de mandarlo con uart_puts */
static char buf[200];

/* -----------------------------------------------------------------------------
 * inicializar_adc — preparar el ADC una sola vez, al arrancar.
 *   1. Pedir el ADC1 al driver -> nos da el "handle" (la llave para usarlo).
 *   2. Configurar los canales de suelo y agua: 12 dB (0..3,3 V), 12 bits.
 *   3. Pasarle el handle a adc.S (adc_guardar_handle) para que lo guarde.
 * ESP_ERROR_CHECK detiene el programa y muestra el error si algun paso falla.
 * --------------------------------------------------------------------------- */
static void inicializar_adc(void)
{
    adc_oneshot_unit_handle_t handle;
    adc_oneshot_unit_init_cfg_t cfg_unidad = { .unit_id = ADC_UNIT_1 };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&cfg_unidad, &handle));

    adc_oneshot_chan_cfg_t cfg_canal = {
        .atten    = ADC_ATTEN_DB_12,        /* rango ~0..3,3 V  */
        .bitwidth = ADC_BITWIDTH_DEFAULT,   /* 12 bits: 0..4095 */
    };
    ESP_ERROR_CHECK(adc_oneshot_config_channel(handle, CANAL_SUELO, &cfg_canal));
    ESP_ERROR_CHECK(adc_oneshot_config_channel(handle, CANAL_AGUA,  &cfg_canal));

    adc_guardar_handle(handle);
}

/* Lee el promedio de los dos sensores (promedio_muestras, logica.S).
 * Devuelve 1 si salio bien, 0 si alguna lectura fallo. */
static int leer_sensores(int *suelo, int *agua)
{
    *suelo = promedio_muestras(CANAL_SUELO);
    *agua  = promedio_muestras(CANAL_AGUA);
    return (*suelo >= 0 && *agua >= 0);
}

/* Porcentajes aproximados sobre el rango del ADC (no calibrados).
 * YL-38: mas seco = valor mayor, por eso la humedad se invierte. */
static int humedad_pct(int suelo) { return (ADC_MAX - suelo) * 100 / ADC_MAX; }
static int agua_pct(int agua)     { return agua * 100 / ADC_MAX; }

/* Linea periodica: valores medidos, que se interpreto y el estado */
static void mostrar_lecturas(int suelo, int agua, int seco, int hay_agua, int estado)
{
    snprintf(buf, sizeof buf,
             "[LECTURA] Suelo: %d%% (raw %d, %s) | Agua: %d%% (raw %d, %s) | %s\r\n",
             humedad_pct(suelo), suelo, seco ? "SECO" : "HUMEDO",
             agua_pct(agua), agua, hay_agua ? "CON AGUA" : "SIN AGUA",
             DESC_ESTADO[estado]);
    uart_puts(buf);
}

static void aviso_alerta(void)
{
    uart_puts("[ALERTA] !!! Se requiere riego pero NO hay agua disponible. "
              "Rellenar el deposito.\r\n");
}

void app_main(void)
{
    int suelo, agua;

    inicializar_adc();

    /* Tiempo para que la PC termine de reconocer el USB y abra el monitor */
    vTaskDelay(pdMS_TO_TICKS(1500));

    uart_puts("\r\n=========== SISTEMA DE RIEGO AUTOMATICO ===========\r\n");

    /* ---------- 1. Lectura inicial: condicion de partida ---------- */
    while (!leer_sensores(&suelo, &agua)) {
        uart_puts("[ERROR] No se pudo leer el ADC, reintentando...\r\n");
        vTaskDelay(pdMS_TO_TICKS(1000));
    }

    /* Todavia no hay estado previo para la histeresis: se compara contra el
     * punto medio entre los dos umbrales de cada sensor. */
    int seco     = suelo > (SUELO_SECO_SOBRE + SUELO_HUMEDO_BAJO) / 2;
    int hay_agua = agua  > (AGUA_HAY_SOBRE   + AGUA_NO_HAY_BAJO)  / 2;
    int estado   = decidir_estado(seco, hay_agua);

    snprintf(buf, sizeof buf,
             "[INICIO] Humedad de suelo: %s (%d%%, raw %d)\r\n"
             "[INICIO] Disponibilidad de agua: %s (%d%%, raw %d)\r\n"
             "[INICIO] Estado inicial: %s\r\n",
             seco ? "SECO" : "HUMEDO", humedad_pct(suelo), suelo,
             hay_agua ? "CON AGUA" : "SIN AGUA", agua_pct(agua), agua,
             DESC_ESTADO[estado]);
    uart_puts(buf);
    if (estado == ESTADO_ALERTA) {
        aviso_alerta();
    }

    /* ---------- 2. Funcionamiento normal ---------- */
    int ciclos_en_alerta = 0;

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(PERIODO_MS));  /* esperar sin bloquear la CPU */

        if (!leer_sensores(&suelo, &agua)) {
            uart_puts("[ERROR] Fallo la lectura del ADC\r\n");
            continue;                           /* probar en el proximo ciclo */
        }

        /* Interpretar cada sensor (histeresis) y combinar los dos */
        int agua_antes = hay_agua;
        seco     = evaluar_umbral(suelo, SUELO_SECO_SOBRE, SUELO_HUMEDO_BAJO, seco);
        hay_agua = evaluar_umbral(agua,  AGUA_HAY_SOBRE,   AGUA_NO_HAY_BAJO, hay_agua);
        int nuevo = decidir_estado(seco, hay_agua);

        mostrar_lecturas(suelo, agua, seco, hay_agua, nuevo);

        if (nuevo != estado) {
            /* Transicion relevante: se informa siempre */
            snprintf(buf, sizeof buf, "[TRANSICION] %s  ->  %s\r\n",
                     DESC_ESTADO[estado], DESC_ESTADO[nuevo]);
            uart_puts(buf);
            estado = nuevo;
            ciclos_en_alerta = 0;
            if (estado == ESTADO_ALERTA) {
                aviso_alerta();
            }
        } else if (estado == ESTADO_ALERTA) {
            /* Sigue en alerta: recordar cada CICLOS_RECORDATORIO ciclos */
            ciclos_en_alerta++;
            if (ciclos_en_alerta % CICLOS_RECORDATORIO == 0) {
                aviso_alerta();
            }
        } else if (estado == ESTADO_REPOSO && agua_antes != hay_agua) {
            /* En reposo el agua no cambia la decision: solo se informa */
            snprintf(buf, sizeof buf,
                     "[INFO] Nivel de agua: %s (sin efecto, suelo humedo)\r\n",
                     hay_agua ? "CON AGUA" : "SIN AGUA");
            uart_puts(buf);
        }
    }
}
