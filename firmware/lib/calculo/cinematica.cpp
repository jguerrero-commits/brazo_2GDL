#include "cinematica.h"

#include <math.h>

namespace {
constexpr float DET_MIN = 1e-6f;  // |det J| = L1·L2·|sen q2| menor que esto: singular
}

Punto Cinematica::directa(Articular q) const {
  return {L1 * cosf(q.q1) + L2 * cosf(q.q1 + q.q2), L1 * sinf(q.q1) + L2 * sinf(q.q1 + q.q2)};
}

bool Cinematica::inversa(Punto p, int codo, Articular& q) const {
  float D = (p.x * p.x + p.y * p.y - L1 * L1 - L2 * L2) / (2 * L1 * L2);
  if (D > 1 + 1e-5f || D < -1 - 1e-5f) return false;
  D = fmaxf(-1, fminf(1, D));  // protege contra el redondeo en la frontera
  q.q2 = atan2f(codo * sqrtf(1 - D * D), D);
  q.q1 = atan2f(p.y, p.x) - atan2f(L2 * sinf(q.q2), L1 + L2 * cosf(q.q2));
  return true;
}

bool Cinematica::resolverJ(Articular q, Punto b, Articular& x) const {
  const float s1 = sinf(q.q1), c1 = cosf(q.q1);
  const float s12 = sinf(q.q1 + q.q2), c12 = cosf(q.q1 + q.q2);
  const float j11 = -L1 * s1 - L2 * s12, j12 = -L2 * s12;
  const float j21 = L1 * c1 + L2 * c12, j22 = L2 * c12;
  const float det = j11 * j22 - j12 * j21;
  if (fabsf(det) < DET_MIN) return false;
  x.q1 = (j22 * b.x - j12 * b.y) / det;  // inversa de 2x2
  x.q2 = (-j21 * b.x + j11 * b.y) / det;
  return true;
}

bool Cinematica::velocidad(Articular q, Punto dp, Articular& dq) const {
  return resolverJ(q, dp, dq);
}

bool Cinematica::aceleracion(Articular q, Articular dq, Punto ddp, Articular& ddq) const {
  // p̈ = J q̈ + J̇ q̇, con J̇ q̇ formado por los términos centrípetos.
  const float w12 = dq.q1 + dq.q2;
  const float jx = -L1 * cosf(q.q1) * dq.q1 * dq.q1 - L2 * cosf(q.q1 + q.q2) * w12 * w12;
  const float jy = -L1 * sinf(q.q1) * dq.q1 * dq.q1 - L2 * sinf(q.q1 + q.q2) * w12 * w12;
  return resolverJ(q, {ddp.x - jx, ddp.y - jy}, ddq);
}
