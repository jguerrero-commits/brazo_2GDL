#include "trayectoria.h"

#include <math.h>

void PerfilTrapezoidal::planear(float distancia, float v, float a) {
  d = fmaxf(distancia, 0);
  vmax = v;
  amax = a;
  if (d == 0 || v <= 0 || a <= 0) {
    ta = tc = T = 0;
    return;
  }
  ta = v / a;
  if (a * ta * ta > d) {  // no alcanza vmax: perfil triangular
    ta = sqrtf(d / a);
    vmax = a * ta;
  }
  tc = d / vmax - ta;
  T = 2 * ta + tc;
}

void PerfilTrapezoidal::evaluar(float t, float& s, float& ds, float& dds) const {
  if (t >= T) {
    s = d;
    ds = dds = 0;
  } else if (t < ta) {  // acelera
    t = fmaxf(t, 0);
    s = 0.5f * amax * t * t;
    ds = amax * t;
    dds = amax;
  } else if (t < ta + tc) {  // velocidad constante
    s = 0.5f * amax * ta * ta + vmax * (t - ta);
    ds = vmax;
    dds = 0;
  } else {  // frena
    const float falta = T - t;
    s = d - 0.5f * amax * falta * falta;
    ds = amax * falta;
    dds = -amax;
  }
}

void Trayectoria::articular(Articular qa, Articular qb, Articular vmax, Articular amax) {
  es_lineal = false;
  q0 = qa;
  delta = {qb.q1 - qa.q1, qb.q2 - qa.q2};
  // La articulación i recorre delta_i·σ: sus límites, divididos entre |delta_i|,
  // son límites para σ. Se usa el más estricto.
  const float distancia[2] = {fabsf(delta.q1), fabsf(delta.q2)};
  const float vm[2] = {vmax.q1, vmax.q2}, am[2] = {amax.q1, amax.q2};
  float v = INFINITY, a = INFINITY;
  for (int i = 0; i < 2; i++) {
    if (distancia[i] > 0) {
      v = fminf(v, vm[i] / distancia[i]);
      a = fminf(a, am[i] / distancia[i]);
    }
  }
  perfil.planear(isinf(v) ? 0 : 1, v, a);
}

void Trayectoria::lineal(const Cinematica& c, int codo_, Punto pa, Punto pb, float v, float a,
                         float q1_cerca_) {
  es_lineal = true;
  cin = c;
  codo = codo_;
  q1_cerca = q1_cerca_;
  p0 = pa;
  const float dx = pb.x - pa.x, dy = pb.y - pa.y;
  const float d = sqrtf(dx * dx + dy * dy);
  u = d > 0 ? Punto{dx / d, dy / d} : Punto{0, 0};
  perfil.planear(d, v, a);
}

bool Trayectoria::evaluar(float t, Referencia& r) const {
  float s, ds, dds;
  perfil.evaluar(t, s, ds, dds);
  if (!es_lineal) {
    r.q = {q0.q1 + delta.q1 * s, q0.q2 + delta.q2 * s};
    r.dq = {delta.q1 * ds, delta.q2 * ds};
    r.ddq = {delta.q1 * dds, delta.q2 * dds};
    return true;
  }
  const Punto p = {p0.x + u.x * s, p0.y + u.y * s};
  const Punto dp = {u.x * ds, u.y * ds};
  const Punto ddp = {u.x * dds, u.y * dds};
  if (!cin.inversa(p, codo, r.q)) return false;
  // atan2 da q1 en (−π, π]: se elige la vuelta más cercana al ángulo inicial.
  r.q.q1 = q1_cerca + remainderf(r.q.q1 - q1_cerca, 2 * (float)M_PI);
  return cin.velocidad(r.q, dp, r.dq) && cin.aceleracion(r.q, r.dq, ddp, r.ddq);
}
