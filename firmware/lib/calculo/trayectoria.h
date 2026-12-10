// trayectoria.h: perfil trapezoidal de velocidad y trayectorias articular (G0)
// y recta en XY (G1), como en la práctica 11. Sin dependencias de Arduino.
#pragma once

#include "cinematica.h"

// Recorrido s(t) de 0 a d: acelera con amax hasta vmax, avanza y frena.
// Si d es corta y no se alcanza vmax, el perfil es triangular.
struct PerfilTrapezoidal {
  float d = 0, vmax = 0, amax = 0;
  float ta = 0, tc = 0, T = 0;  // tiempos de aceleración, de velocidad constante y total [s]

  void planear(float distancia, float v, float a);
  void evaluar(float t, float& s, float& ds, float& dds) const;  // después de T: s = d
};

struct Referencia {
  Articular q, dq, ddq;  // [rad], [rad/s], [rad/s²]
};

class Trayectoria {
 public:
  // G0: de qa a qb en línea recta en el espacio articular. Las dos
  // articulaciones empiezan y terminan juntas sin pasar sus límites.
  void articular(Articular qa, Articular qb, Articular vmax, Articular amax);
  // G1: recta de pa a pb con rapidez máxima v [m/s] y aceleración a [m/s²].
  // q1_cerca: ángulo de la base al empezar, para elegir la vuelta de q1.
  void lineal(const Cinematica& c, int codo, Punto pa, Punto pb, float v, float a, float q1_cerca);

  float duracion() const { return perfil.T; }
  // Referencia en el instante t [s]; false si la cinemática inversa falla.
  bool evaluar(float t, Referencia& r) const;

 private:
  bool es_lineal = false;
  PerfilTrapezoidal perfil;
  Articular q0 = {0, 0}, delta = {0, 0};  // articular: q = q0 + delta·σ, con σ de 0 a 1
  Cinematica cin = {0, 0};
  int codo = 1;
  float q1_cerca = 0;
  Punto p0 = {0, 0}, u = {0, 0};          // lineal: p = p0 + u·s
};
