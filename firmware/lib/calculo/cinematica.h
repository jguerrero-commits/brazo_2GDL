// cinematica.h: cinemática del SCARA de 2 GDL (prácticas 9 y 10).
// Ángulos en radianes y longitudes en metros. Sin dependencias de Arduino.
#pragma once

struct Punto {
  float x, y;
};

struct Articular {
  float q1, q2;
};

struct Cinematica {
  float L1, L2;

  Punto directa(Articular q) const;
  // codo = +1: rama con q2 >= 0; -1: rama con q2 <= 0. false si p está fuera de alcance.
  bool inversa(Punto p, int codo, Articular& q) const;
  // q̇ = J⁻¹ ṗ. false si el jacobiano es singular.
  bool velocidad(Articular q, Punto dp, Articular& dq) const;
  // q̈ = J⁻¹ (p̈ − J̇ q̇). false si el jacobiano es singular.
  bool aceleracion(Articular q, Articular dq, Punto ddp, Articular& ddq) const;

 private:
  bool resolverJ(Articular q, Punto b, Articular& x) const;  // resuelve J x = b
};
