// parametros.h: valores ajustables por el puerto serie y guardados en la flash.
#pragma once
#include <Print.h>

struct Parametros {
  float sentido_motor;         // +1 o -1: invierte el giro del motor de la base
  float sentido_encoder;       // +1 o -1: invierte el signo de las cuentas
  float cuentas_vuelta;        // cuentas del encoder por vuelta de la base
  float q1_min, q1_max;        // límites de la base [°]; activos después de CERO
  float pwm_max;               // PWM máximo de la base [%]
  float servo_min, servo_max;  // pulsos permitidos al servo [µs]
  float L1, L2;                // longitudes de los eslabones [m]
  float m1, m2;                // masas de los eslabones [kg]
};

extern Parametros par;

void parametros_cargar();                                       // flash o valores por defecto
bool parametros_guardar();                                      // escribe todos en la flash
const char* parametros_fijar(const char* nombre, float valor);  // nullptr = aceptado
void parametros_listar(Print& salida);
