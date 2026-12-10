// servo.h: calibración lineal del codo con dos puntos medidos.
// En cada punto se anota el ángulo físico (transportador), el pulso enviado
// y el voltaje del potenciómetro.
#pragma once
#include <math.h>

struct CalibracionServo {
  float q_a, us_a, mv_a;  // punto A: ángulo [°], pulso [µs], potenciómetro [mV]
  float q_b, us_b, mv_b;  // punto B

  bool valida() const {
    return fabsf(q_b - q_a) >= 5 && fabsf(us_b - us_a) >= 10 && fabsf(mv_b - mv_a) >= 20;
  }
  // Ángulo deseado → pulso que hay que enviar.
  float pulso(float q) const { return us_a + (q - q_a) * (us_b - us_a) / (q_b - q_a); }
  // Pulso → ángulo al que lleva (inversa de pulso()).
  float anguloDePulso(float us) const { return q_a + (us - us_a) * (q_b - q_a) / (us_b - us_a); }
  // Voltaje del potenciómetro → ángulo medido.
  float angulo(float mv) const { return q_a + (mv - mv_a) * (q_b - q_a) / (mv_b - mv_a); }
};
