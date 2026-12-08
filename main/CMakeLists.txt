# Cada vez que crees un archivo nuevo (logica.S, gpio.S, ...) agregalo a SRCS.
idf_component_register(
    SRCS "main.c" "logica.S" "adc.S" "uart.S"
    INCLUDE_DIRS "."
    PRIV_REQUIRES esp_adc freertos    # esp_adc = driver del ADC (adc_oneshot_*)
)
