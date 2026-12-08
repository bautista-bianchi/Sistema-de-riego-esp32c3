 #include "riego.h"
.equ N_MUESTRAS,  8
.equ LOG2_MUESTRAS,  3  

.section .text
.global promedio_muestras
.global evaluar_umbral
.global decidir_estado
.extern adc_leer


 .align 2

/* -----------------------------------------------------------------------------
 * promedio_muestras(canal)  a0 = canal ADC
 * Toma 8 lecturas y devuelve el promedio en a0 (-1 si alguna lectura fallo).
 * La division por 8 se hace con srli (1 ciclo) en lugar de div (hasta 12+).
 * Pila: ra, s0 = canal, s1 = suma, s2 = contador
 * --------------------------------------------------------------------------- */

 promedio_muestras:
    addi sp, sp, -16
    sw   ra, 12(sp)
    sw   s0, 8(sp)  
    sw   s1, 4(sp) 
    sw   s2, 0(sp)

    mv s0, a0  #s0 = canal
    addi s1, zero, 0 # s1 = suma
    addi s2, zero, N_MUESTRAS # s2= muestras restantes

prom_loop:
    mv a0, s0 # a0 = canal/lectura
    call adc_leer
    bltz a0, prom_fin # si hay error, llama a prom_fin
    add s1, s1, a0 # suma += lectura
    addi s2, s2, -1
    bnez s2, prom_loop # loop

    srli a0, s1, LOG2_MUESTRAS 
    # promedio = suma /8

prom_fin:  # si hay error
    lw   s2, 0(sp)
    lw   s1, 4(sp)
    lw   s0, 8(sp)
    lw   ra, 12(sp)
    addi sp, sp, 16
    ret


#si un valor oscila cerca del limite, se considera un umbral
# para no generar falsos cambios de estado
#evaluar_umbral(valor (a0), umbral_on (a1), umbral_off (a2), estado_prev (a3))
.align 2
evaluar_umbral:
    blt a1, a0, umbral_activo
    blt a0, a2, umbral_inactivo
    mv a0, a3  #actualiza valor previo
    ret

umbral_activo: # si valor > umbral_on --> valor = 1
addi a0, zero , 1  
ret

umbral_inactivo: # si valor < umbral_off --> valor = 0
addi a0, zero, 0 
ret

.align 2
# 
#decidir_estado(suelo_seco (a0), hay_agua(a1))

decidir_estado:
    beqz a0, estado_reposo # suelo seco = false
    bnez a1, estado_regando # hay_agua = true
    addi a0, zero, ESTADO_ALERTA # seco y sin agua
    ret

estado_reposo:
addi a0, zero, ESTADO_REPOSO
ret

estado_regando:
addi a0, zero, ESTADO_REGANDO 
ret