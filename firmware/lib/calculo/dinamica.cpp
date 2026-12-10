#include "dinamica.h"

#include <math.h>

namespace {

constexpr float VELOCIDAD_MIN = 1e-3f;  // [rad/s] por debajo, sin compensar Coulomb

// Constantes del modelo de la práctica 10 con barras uniformes.
struct Constantes {
  float alfa, beta, delta;
};

Constantes constantes(const Dinamica& d) {
  const float lc1 = d.L1 / 2, lc2 = d.L2 / 2;
  const float I1 = d.m1 * d.L1 * d.L1 / 12, I2 = d.m2 * d.L2 * d.L2 / 12;
  return {I1 + I2 + d.m1 * lc1 * lc1 + d.m2 * (d.L1 * d.L1 + lc2 * lc2),  // alfa
          d.m2 * d.L1 * lc2,                                              // beta
          I2 + d.m2 * lc2 * lc2};                                         // delta
}

}  // namespace

float Dinamica::M11(float q2) const {
  const Constantes k = constantes(*this);
  return k.alfa + 2 * k.beta * cosf(q2);
}

float Dinamica::parBase(Articular q, Articular dq, Articular ddq) const {
  const Constantes k = constantes(*this);
  const float M11 = k.alfa + 2 * k.beta * cosf(q.q2);
  const float M12 = k.delta + k.beta * cosf(q.q2);
  const float h = k.beta * sinf(q.q2);
  return M11 * ddq.q1 + M12 * ddq.q2 - h * (2 * dq.q1 * dq.q2 + dq.q2 * dq.q2);
}

float Prealimentacion::voltaje(const Dinamica& d, const Referencia& r) const {
  if (modo == 0) return 0;
  const float w = r.dq.q1;
  const float signo = w > VELOCIDAD_MIN ? 1 : (w < -VELOCIDAD_MIN ? -1 : 0);
  const float friccion = k_v * w + v_c * signo;
  if (modo == 1) return friccion + k_a * r.ddq.q1;
  return friccion + c_par * (J_r * r.ddq.q1 + d.parBase(r.q, r.dq, r.ddq));
}
