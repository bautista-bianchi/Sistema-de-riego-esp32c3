/* =============================================================================
 * uart.S — Comunicacion serie con la PC (RISC-V assembly)
 *
 * Misma estructura que ejercicio_uart.S (Practica 11, diapositivas 18 a 21):
 *   uart_send(c)     envia un caracter                a0 = caracter
 *   uart_puts(str)   envia un texto terminado en 0    a0 = direccion del texto
 *                    devuelve en a0 cuantos caracteres envio
 *
 * UNICA DIFERENCIA CON LA CLASE: las direcciones y los bits.
 * La SuperMini no tiene conversor USB-serie: el cable USB llega al periferico
 * USB-Serial/JTAG del C3 (el "UART0 por USB nativo" de la diapositiva 4 de la
 * Practica 11). Los registros de UART0 (0x60000000) en esta placa sacan los
 * datos por GPIO21/GPIO20 y no llegan a la PC, por eso se usan estos:
 *
 *   EP1_REG       (base + 0x00)  dato a enviar (bits 7:0)
 *                                -> cumple el papel de UART_FIFO_REG
 *   EP1_CONF_REG  (base + 0x04)  -> cumple el papel de UART_STATUS_REG
 *       bit 0  WR_DONE     escribir 1 = "mandar a la PC lo que cargue"
 *       bit 1  DATA_FREE   1 = hay lugar para escribir   (clase: TX_FULL)
 *
 * Igual que en la clase, no se configura nada (diapositiva 16): el sistema
 * ya deja el puerto listo; nosotros solo enviamos.
 *
 * Solo se transmite: la consigna pide reportar a la PC, que no manda nada.
 * Por eso no hay uart_receive (si hiciera falta, se agrega).
 * ============================================================================= */

.section .text
.global uart_send
.global uart_puts

# direcciones de registros
.equ USJ_BASE,          0x60043000
.equ USJ_EP1_REG,       (USJ_BASE + 0x00)      # dato
.equ USJ_EP1_CONF_REG,  (USJ_BASE + 0x04)  # leyendolo se sabe el estado, y escribiendo se le da ordenes

# mascaras de bits (primeros 2 bits de EP1_CONF_REG)
.equ WR_DONE_BIT,       (1 << 0) # = 1. Bit de escritura
.equ DATA_FREE_BIT,     (1 << 1) # = 2. Indica si hay lugar para cargar un byte

#cuantas veces pregunta si hay lugar antes de rendirse
.equ TIMEOUT_TX,        50000

/* -----------------------------------------------------------------------------
 * uart_send — envia un caracter.          Parametro: a0 = caracter
 *
 * Como en la clase: esperar a que haya lugar y escribir el caracter con sw.
 * Diferencias:
 *   - se pregunta "hay lugar?" (DATA_FREE = 1) en vez de "esta lleno?"
 *     (TX_FULL = 1), por eso el salto usa bnez hacia la escritura.
 *   - despues de escribir hay que avisar WR_DONE: el USB manda los datos en
 *     paquetes, y el paquete sale recien cuando se lo indica.
 *   - la espera tiene un limite (TIMEOUT_TX), contado con t2.
 * Funcion hoja (no llama a nadie): no necesita guardar ra ni usar la pila.
 * --------------------------------------------------------------------------- */


 #uart_send(caracter)
.align 2
uart_send:
    li   t2, TIMEOUT_TX             # t2 = intentos restantes
    li   t0, USJ_EP1_CONF_REG       # t0 = direccion del registro de estado
uart_send_wait:
    lw   t1, 0(t0)                  #leer estado
    andi t1, t1, DATA_FREE_BIT      
    bnez t1, uart_send_write        # si hay lugar (t1 = 1), escribe
    addi t2, t2, -1                 # si no hay lugar (t1 = 0), un intento menos
    bnez t2, uart_send_wait         # si quedan intentos, vuelve a probar
    ret                             # no hay mas intentos

uart_send_write:
    li   t0, USJ_EP1_REG
    sw   a0, 0(t0)                 # cargar el caracter
    li   t0, USJ_EP1_CONF_REG
    li   t1, WR_DONE_BIT
    sw   t1, 0(t0)                 # avisar: mandar el paquete a la PC     
    ret

/* -----------------------------------------------------------------------------
 * uart_puts envia un texto terminado en NULL (0).
 * Parametro: a0 = direccion del texto.   Retorna: a0 = caracteres enviados.
 *
 * Igual que la clase (diapositivas 19 y 20): s0 = puntero, s1 = contador,
 * bucle hasta encontrar el 0, llamando a uart_send con cada caracter.
 * --------------------------------------------------------------------------- */
.align 2
uart_puts:
    addi sp, sp, -16                #reservar pila porque luego llama a uart_send
    sw   ra, 12(sp)                
    sw   s0, 8(sp)                  
    sw   s1, 4(sp)                 

    mv   s0, a0                     # s0 = puntero al texto
    li   s1, 0                      # s1 = contador

puts_loop:
    lb   a0, 0(s0)                 # lee el caracter
    beqz a0, puts_end              # si es null, termina
    call uart_send                 # envia el caracter con uart_send
    addi s0, s0, 1                 # pasa al siguiente
    addi s1, s1, 1                 # contador
    j    puts_loop

puts_end:
    mv   a0, s1                   # retorna el contador
    lw   s1, 4(sp)               
    lw   s0, 8(sp)             
    lw   ra, 12(sp)               
    addi sp, sp, 16                 
    ret
