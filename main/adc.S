/* =============================================================================
 * adc.S — Lectura del ADC (RISC-V assembly)
 *
 *   adc_guardar_handle(handle)  guarda el handle del ADC1     a0 = handle
 *   adc_leer(canal)             lee un canal del ADC1         a0 = canal
 *                               devuelve en a0 el valor (0..4095) o -1 si error
 *
 * El handle lo crea main.c (inicializar_adc) con el driver de ESP-IDF y se lo
 * pasa a este modulo una sola vez al arrancar. adc_leer llama al driver
 * adc_oneshot_read(handle, canal, &resultado) siguiendo la convencion ilp32:
 * argumentos en a0, a1, a2 y retorno (codigo de error) en a0.
 * ============================================================================= */

.extern adc_oneshot_read

.section .data
.align 2
_adc_handle: .word 0                # aca se guarda el handle

.section .text
.global adc_guardar_handle
.global adc_leer

/* -----------------------------------------------------------------------------
 * adc_guardar_handle — guarda la "llave" del ADC que C le pasa al arrancar.
 * Parametro: a0 = handle.   Funcion hoja: no usa la pila.
 * --------------------------------------------------------------------------- */
.align 2
adc_guardar_handle:
    la   t0, _adc_handle
    sw   a0, 0(t0)                  # guardar el handle que llego en a0
    ret

/* -----------------------------------------------------------------------------
 * adc_leer — le pide al driver que lea un canal.
 * Parametro: a0 = canal.   Retorna: a0 = valor medido (0..4095) o -1 si error.
 *
 *   1. Reservar pila y guardar ra (vamos a hacer call).
 *   2. Acomodar los 3 argumentos que pide adc_oneshot_read.
 *   3. Llamar al driver y verificar el codigo de error.
 *   4. Restaurar todo y devolver el resultado en a0.
 *
 * Pila (16 bytes, sp multiplo de 16):
 *      sp+12  [ ra ]
 *      sp+0   [ resultado que escribe el driver ]
 * --------------------------------------------------------------------------- */
.align 2
adc_leer:
    addi sp, sp, -16                # reservar pila
    sw   ra, 12(sp)                 # guardar ra

    mv   a1, a0                     # el canal llego en a0, el driver lo espera en a1
    la   t0, _adc_handle
    lw   a0, 0(t0)                  # a0 = handle
    mv   a2, sp                     # a2 = direccion de 0(sp), donde va el resultado
    call adc_oneshot_read           # a0 = codigo de error (0 = ESP_OK)

    bnez a0, adc_leer_error         # si hubo error -> devolver -1
    lw   a0, 0(sp)                  # leer el valor que escribio el driver
    j    adc_leer_fin

adc_leer_error:
    addi a0, zero, -1               # -1 = error

adc_leer_fin:
    lw   ra, 12(sp)                 # restaurar ra
    addi sp, sp, 16                 # liberar pila
    ret
