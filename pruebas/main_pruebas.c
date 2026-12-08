/* =============================================================================
 * main_pruebas.c — Proyecto 17: Sistema de riego automatico (ESP32-C3)
 * Version reconstruida paso a paso.
 *
 * Paso 1: prueba de decidir_estado (logica.S) con las 4 combinaciones.
 * Paso 2: prueba de evaluar_umbral (logica.S): zonas de la histeresis y bordes.
 * Paso 3: inicializar_adc() + lectura cruda y promediada de los dos sensores
 *         cada 1 s (prueba adc_leer de ADC.S y promedio_muestras de logica.S).
 * ============================================================================= */
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_err.h"
#include "esp_adc/adc_oneshot.h"
#include "riego.h"

static const char *const NOMBRE_ESTADO[] = {
    [ESTADO_REPOSO]  = "REPOSO",
    [ESTADO_REGANDO] = "REGANDO",
    [ESTADO_ALERTA]  = "ALERTA",
};

/* Paso 1: prueba las 4 combinaciones y compara con el resultado esperado */
static void probar_decidir_estado(void)
{
    static const int casos[4][3] = {
        /* suelo_seco, hay_agua, esperado */
        { 0, 0, ESTADO_REPOSO  },
        { 0, 1, ESTADO_REPOSO  },
        { 1, 0, ESTADO_ALERTA  },
        { 1, 1, ESTADO_REGANDO },
    };
    int errores = 0;

    printf("--- Paso 1: decidir_estado ---\n");
    for (int i = 0; i < 4; i++) {
        int r = decidir_estado(casos[i][0], casos[i][1]);
        int ok = (r == casos[i][2]);
        errores += !ok;
        printf("decidir_estado(%d,%d) = %d %-8s %s\n",
               casos[i][0], casos[i][1], r,
               (r >= 0 && r <= 2) ? NOMBRE_ESTADO[r] : "???",
               ok ? "OK" : "<-- MAL");
    }
    printf("%s\n", errores ? "Hay errores, revisar logica.S" : "Todo OK");
}

/* -----------------------------------------------------------------------------
 * Paso 2: prueba de evaluar_umbral (histeresis) con umbrales fijos.
 *
 *   umbral_off = 2400          umbral_on = 2800
 *   0 ------------|---- zona ----|------------ 4095
 *      -> 0          mantiene       -> 1
 *                   estado_prev
 *
 * Se prueba cada zona con estado previo 0 y 1, y tambien los bordes exactos
 * (2400 y 2800): como las comparaciones son estrictas (blt), los bordes
 * caen en la zona intermedia y mantienen el estado previo.
 * --------------------------------------------------------------------------- */
#define PRUEBA_ON   2800
#define PRUEBA_OFF  2400

static void probar_evaluar_umbral(void)
{
    static const int casos[][3] = {
        /* valor, estado_prev, esperado */
        { 2300, 0, 0 },     /* debajo de off -> 0          */
        { 2300, 1, 0 },
        { 2600, 0, 0 },     /* zona intermedia -> mantiene */
        { 2600, 1, 1 },
        { 2900, 0, 1 },     /* arriba de on -> 1           */
        { 2900, 1, 1 },
        { 2400, 0, 0 },     /* borde off -> mantiene       */
        { 2400, 1, 1 },
        { 2800, 0, 0 },     /* borde on -> mantiene        */
        { 2800, 1, 1 },
    };
    const int n = sizeof casos / sizeof casos[0];
    int errores = 0;

    printf("--- Paso 2: evaluar_umbral (on=%d, off=%d) ---\n", PRUEBA_ON, PRUEBA_OFF);
    for (int i = 0; i < n; i++) {
        int r = evaluar_umbral(casos[i][0], PRUEBA_ON, PRUEBA_OFF, casos[i][1]);
        int ok = (r == casos[i][2]);
        errores += !ok;
        printf("evaluar_umbral(%d, prev=%d) = %d %s\n",
               casos[i][0], casos[i][1], r, ok ? "OK" : "<-- MAL");
    }
    printf("%s\n", errores ? "Hay errores, revisar logica.S" : "Todo OK");
}

/* -----------------------------------------------------------------------------
 * inicializar_adc — preparar el ADC una sola vez, al arrancar.
 *
 *   1. Pedir el ADC1 al driver  -> nos da el "handle" (la llave para usarlo).
 *   2. Configurar los canales de suelo y agua:
 *        - atenuacion 12 dB: medir de ~0 a 3,3 V (sin ella, solo hasta ~1 V)
 *        - 12 bits: resultados de 0 a 4095
 *   3. Pasarle el handle a ADC.S (adc_guardar_handle) para que lo guarde.
 *
 * ESP_ERROR_CHECK detiene el programa y muestra el error si algun paso falla.
 * --------------------------------------------------------------------------- */
static void inicializar_adc(void)
{
    /* Paso 1: pedir el ADC1 */
    adc_oneshot_unit_handle_t handle;
    adc_oneshot_unit_init_cfg_t cfg_unidad = { .unit_id = ADC_UNIT_1 };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&cfg_unidad, &handle));

    /* Paso 2: elegir la "escala" y aplicarla a cada canal */
    adc_oneshot_chan_cfg_t cfg_canal = {
        .atten    = ADC_ATTEN_DB_12,         /* rango ~0..3,3 V */
        .bitwidth = ADC_BITWIDTH_DEFAULT,    /* 12 bits: 0..4095 */
    };
    ESP_ERROR_CHECK(adc_oneshot_config_channel(handle, CANAL_SUELO, &cfg_canal));
    ESP_ERROR_CHECK(adc_oneshot_config_channel(handle, CANAL_AGUA,  &cfg_canal));

    /* Paso 3: darle la llave al assembler */
    adc_guardar_handle(handle);
}

void app_main(void)
{
    inicializar_adc();

    /* Tiempo para que la PC termine de reconocer el USB y abra el monitor */
    vTaskDelay(pdMS_TO_TICKS(1500));

    printf("=== RIEGO DESDE CERO ===\n");

    /* Paso 4: prueba de uart.S (uart_puts y uart_send) */
    uart_puts("=== Prueba uart.S ===\r\n");
    uart_send('O');
    uart_send('K');
    uart_send('\r');
    uart_send('\n');

    probar_decidir_estado();
    probar_evaluar_umbral();

    /* Paso 3: prueba del ADC y de promedio_muestras, cada 1 s.
     * Con el sensor quieto, "prom" deberia quedar cerca de "raw" y variar
     * menos entre una linea y la siguiente (el promedio filtra el ruido).
     * Mojar / secar los sensores y mirar como cambian los numeros.
     * -1 significa que hubo error al leer el ADC. */
    printf("--- Paso 3: ADC (raw = 1 lectura, prom = promedio de 8) ---\n");
    while (1) {
        int suelo      = adc_leer(CANAL_SUELO);
        int suelo_prom = promedio_muestras(CANAL_SUELO);
        int agua       = adc_leer(CANAL_AGUA);
        int agua_prom  = promedio_muestras(CANAL_AGUA);
        printf("suelo: raw %4d prom %4d   |   agua: raw %4d prom %4d\n",
               suelo, suelo_prom, agua, agua_prom);
        vTaskDelay(pdMS_TO_TICKS(1000));   /* esperar 1 s sin bloquear la CPU */
    }
}
