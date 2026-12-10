// hardware.h: acceso directo a sensores y actuadores, sin lógica de mando.
#pragma once
#include <stdint.h>

namespace hw {

bool iniciar();           // false si no se pudo configurar el PWM
int32_t cuentas();        // posición del encoder de la base [cuentas]
void ponerCero();         // cuentas = 0
void motor(float pwm);    // [-100, 100] %; 0 deja el motor libre
void servo(int us);       // ancho de pulso [µs]; 0 = sin pulsos (servo libre)
int pot_mV();             // voltaje en el pin del ADC [mV]
bool home();              // true = pestaña de home detectada

}  // namespace hw
