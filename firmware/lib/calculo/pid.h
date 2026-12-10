// pid.h: PID de posición con anti-windup. Sin dependencias de Arduino.
#pragma once
#include <math.h>

struct Pid {
  float kp = 0, ki = 0, kd = 0;  // ganancias
  float salida_max = 0;          // la salida se limita a ±salida_max
  float integral = 0;            // estado: ki·∫e dt, en unidades de la salida

  void reiniciar() { integral = 0; }

  // e: error de posición, de: error de velocidad, dt: periodo [s].
  float actualizar(float e, float de, float dt) {
    const float pd = kp * e + kd * de;
    // Anti-windup: no se integra si la salida está saturada y el error la
    // empujaría más hacia la saturación.
    const float u = pd + integral;
    const bool saturada = fabsf(u) >= salida_max;
    if (!saturada || (u > 0) != (e > 0)) integral += ki * e * dt;
    integral = limitar(integral, salida_max);
    return limitar(pd + integral, salida_max);
  }

  static float limitar(float x, float maximo) { return x > maximo ? maximo : (x < -maximo ? -maximo : x); }
};
