// parametros.h: valores ajustables por el puerto serie y guardados en la flash.
#pragma once
#include <Print.h>

#include "servo.h"

struct Parametros {
  float sentido_motor;         // +1 o -1: invierte el giro del motor de la base
  float sentido_encoder;       // +1 o -1: invierte el signo de las cuentas
  float cuentas_vuelta;        // cuentas del encoder por vuelta de la base
  float q1_min, q1_max;        // límites de la base [°]; activos después del cero
  float pwm_max;               // PWM máximo de la base [%]
  float servo_min, servo_max;  // pulsos permitidos al servo [µs]
  float L1, L2;                // longitudes de los eslabones [m]
  float m1, m2;                // masas de los eslabones [kg]
  // Lazo cerrado de la base: el PID entrega voltios.
  float kp, ki, kd;            // [V/rad], [V/(rad·s)], [V·s/rad]
  float v_fuente;              // voltaje en el motor con PWM al 100 % [V]
  float home_sentido;          // +1 o -1: sentido en que se busca el home
  float home_pwm;              // PWM durante la búsqueda del home [%]
  CalibracionServo servo;      // dos puntos medidos del codo
  // Trayectorias.
  float v1_max, a1_max;        // base [°/s], [°/s²]
  float v2_max, a2_max;        // codo [°/s], [°/s²]
  float f_defecto;             // rapidez de G1 si no se indica F [mm/min]
  float a_xy;                  // aceleración sobre la recta de G1 [mm/s²]
  float codo;                  // +1 o -1: rama de la cinemática inversa (signo de q2)
  // Prealimentación de la base (ver dinamica.h).
  float ff;                    // 0: solo PID, 1: modelo del motor, 2: dinámica inversa
  float k_v, k_a, v_c;         // modelo identificado [V·s/rad], [V·s²/rad], [V]
  float c_par;                 // voltios por N·m en la base [V/(N·m)]
  float J_r;                   // inercia del rotor reflejada a la base [kg·m²]
};

extern Parametros par;

void parametros_cargar();   // flash o valores por defecto
bool parametros_guardar();  // escribe todos en la flash
// nullptr = aceptado. Con el brazo en movimiento solo se aceptan los
// parámetros marcados como ajustables en marcha (las ganancias).
const char* parametros_fijar(const char* nombre, float valor, bool en_movimiento);
void parametros_listar(Print& salida);
