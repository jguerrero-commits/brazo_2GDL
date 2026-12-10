// dinamica.h: modelo dinámico del SCARA (práctica 10) y prealimentación de la base.
// Los eslabones se modelan como barras uniformes. Sin dependencias de Arduino.
#pragma once

#include "trayectoria.h"

struct Dinamica {
  float m1, m2, L1, L2;  // [kg], [m]

  // Inercia de la base M11, que depende del codo [kg·m²].
  float M11(float q2) const;
  // Par del brazo en la base para q, q̇, q̈ (sin el motor):
  // τ1 = M11 q̈1 + M12 q̈2 − h (2 q̇1 q̇2 + q̇2²) [N·m].
  float parBase(Articular q, Articular dq, Articular ddq) const;
};

// Voltaje de prealimentación de la base, calculado sobre la referencia.
//   modo 0: sin prealimentación (solo PID)
//   modo 1: modelo del motor identificado: k_v q̇ + k_a q̈ + v_c sign(q̇)
//   modo 2: dinámica inversa: k_v q̇ + v_c sign(q̇) + c·[(J_r + M11) q̈1 + M12 q̈2 − h(...)]
struct Prealimentacion {
  int modo;
  float k_v, k_a, v_c;  // [V·s/rad], [V·s²/rad], [V]
  float c_par;          // voltios por N·m en la base [V/(N·m)]
  float J_r;            // inercia del rotor reflejada a la base [kg·m²]

  float voltaje(const Dinamica& d, const Referencia& r) const;
};
