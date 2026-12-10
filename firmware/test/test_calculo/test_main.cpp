// Pruebas de lib/calculo en la PC: pio test -e pruebas
#include <math.h>
#include <unity.h>

#include "cinematica.h"
#include "derivada.h"
#include "dinamica.h"
#include "pid.h"
#include "servo.h"
#include "trayectoria.h"

constexpr float GRADOS = 180.0f / (float)M_PI;

void setUp() {}
void tearDown() {}

// --- PID ---

void test_pid_proporcional_y_derivativo() {
  Pid pid;
  pid.kp = 2;
  pid.kd = 0.5;
  pid.salida_max = 10;
  TEST_ASSERT_FLOAT_WITHIN(1e-6, 2 * 0.5 + 0.5 * -1, pid.actualizar(0.5, -1, 0.002));
}

void test_pid_satura() {
  Pid pid;
  pid.kp = 100;
  pid.salida_max = 10;
  TEST_ASSERT_EQUAL_FLOAT(10, pid.actualizar(1, 0, 0.002));
  TEST_ASSERT_EQUAL_FLOAT(-10, pid.actualizar(-1, 0, 0.002));
}

void test_pid_antiwindup() {
  Pid pid;
  pid.ki = 100;
  pid.salida_max = 1;
  for (int i = 0; i < 1000; i++) pid.actualizar(1, 0, 0.01);
  TEST_ASSERT_EQUAL_FLOAT(1, pid.integral);  // no creció más allá de la saturación
  // Con el error al revés, la salida baja de inmediato.
  TEST_ASSERT_TRUE(pid.actualizar(-1, 0, 0.01) < 1);
}

// --- Derivada ---

void test_derivada_de_una_rampa() {
  DerivadaVentana<10> d;
  const float dt = 0.002;
  float v = 0;
  for (int k = 0; k < 30; k++) v = d.actualizar(2 * k * dt, dt);  // x = 2t
  TEST_ASSERT_FLOAT_WITHIN(1e-4, 2, v);
}

void test_derivada_reiniciada_vale_cero() {
  DerivadaVentana<10> d;
  d.reiniciar(5);
  TEST_ASSERT_EQUAL_FLOAT(0, d.actualizar(5, 0.002));
}

// --- Calibración del servo ---

void test_calibracion_servo() {
  CalibracionServo c = {0, 1500, 1000, 90, 1700, 2000};
  TEST_ASSERT_TRUE(c.valida());
  TEST_ASSERT_FLOAT_WITHIN(1e-3, 1600, c.pulso(45));
  TEST_ASSERT_FLOAT_WITHIN(1e-3, 45, c.anguloDePulso(1600));
  TEST_ASSERT_FLOAT_WITHIN(1e-3, 45, c.angulo(1500));
}

void test_calibracion_sin_puntos_no_es_valida() {
  CalibracionServo c = {0, 1500, 0, 0, 1500, 0};
  TEST_ASSERT_FALSE(c.valida());
}

// --- Cinemática ---

const Cinematica brazo = {0.30, 0.25};  // brazo de la práctica 11

void test_inversa_deshace_directa() {
  const Articular q = {0.3, 1.2};
  Articular r;
  TEST_ASSERT_TRUE(brazo.inversa(brazo.directa(q), +1, r));
  TEST_ASSERT_FLOAT_WITHIN(1e-4, q.q1, r.q1);
  TEST_ASSERT_FLOAT_WITHIN(1e-4, q.q2, r.q2);
}

void test_inversa_fuera_de_alcance() {
  Articular r;
  TEST_ASSERT_FALSE(brazo.inversa({0.6, 0}, +1, r));
}

void test_velocidad_con_diferencias_finitas() {
  const Articular q = {0.4, 1.0}, dq = {0.7, -0.3};
  const float h = 1e-3;
  const Punto p0 = brazo.directa(q);
  const Punto p1 = brazo.directa({q.q1 + dq.q1 * h, q.q2 + dq.q2 * h});
  Articular r;
  TEST_ASSERT_TRUE(brazo.velocidad(q, {(p1.x - p0.x) / h, (p1.y - p0.y) / h}, r));
  TEST_ASSERT_FLOAT_WITHIN(5e-3, dq.q1, r.q1);
  TEST_ASSERT_FLOAT_WITHIN(5e-3, dq.q2, r.q2);
}

void test_aceleracion_con_diferencias_finitas() {
  // q(t) = q0 + w t + a t²/2; p̈(0) por diferencias centrales.
  const Articular q0 = {0.4, 1.0}, w = {0.7, -0.3}, a = {1.5, 2.0};
  const float h = 1e-2;
  auto p = [&](float t) {
    return brazo.directa({q0.q1 + w.q1 * t + a.q1 * t * t / 2, q0.q2 + w.q2 * t + a.q2 * t * t / 2});
  };
  const Punto pm = p(-h), pc = p(0), pp = p(h);
  const Punto ddp = {(pp.x - 2 * pc.x + pm.x) / (h * h), (pp.y - 2 * pc.y + pm.y) / (h * h)};
  Articular r;
  TEST_ASSERT_TRUE(brazo.aceleracion(q0, w, ddp, r));
  TEST_ASSERT_FLOAT_WITHIN(0.05, a.q1, r.q1);
  TEST_ASSERT_FLOAT_WITHIN(0.05, a.q2, r.q2);
}

void test_singular_brazo_extendido() {
  Articular r;
  TEST_ASSERT_FALSE(brazo.velocidad({0.2, 0}, {0.1, 0.1}, r));
}

// --- Trayectorias ---

void test_perfil_trapezoidal_practica11() {
  PerfilTrapezoidal p;
  p.planear(0.5, 0.6, 1.5);
  TEST_ASSERT_FLOAT_WITHIN(1e-4, 0.4, p.ta);
  TEST_ASSERT_FLOAT_WITHIN(1e-4, 1.23333, p.T);
  float s, ds, dds;
  p.evaluar(p.T / 2, s, ds, dds);
  TEST_ASSERT_FLOAT_WITHIN(1e-4, 0.25, s);
  TEST_ASSERT_FLOAT_WITHIN(1e-4, 0.6, ds);
  p.evaluar(10, s, ds, dds);
  TEST_ASSERT_EQUAL_FLOAT(0.5, s);
  TEST_ASSERT_EQUAL_FLOAT(0, ds);
}

void test_perfil_triangular() {
  PerfilTrapezoidal p;
  p.planear(0.1, 0.6, 1.5);
  TEST_ASSERT_FLOAT_WITHIN(1e-4, sqrtf(0.1 / 1.5), p.ta);
  TEST_ASSERT_FLOAT_WITHIN(1e-4, 0, p.tc);
  TEST_ASSERT_TRUE(p.vmax < 0.6);
}

void test_articular_sincroniza_y_respeta_limites() {
  Trayectoria t;
  t.articular({0, 0}, {1, 0.5}, {1, 1}, {2, 2});
  TEST_ASSERT_FLOAT_WITHIN(1e-4, 1.5, t.duracion());  // la base manda: v = 1, a = 2
  Referencia r;
  t.evaluar(t.duracion() / 2, r);
  TEST_ASSERT_FLOAT_WITHIN(1e-4, 1.0, r.dq.q1);
  TEST_ASSERT_FLOAT_WITHIN(1e-4, 0.5, r.dq.q2);  // codo a la mitad de su límite
  t.evaluar(t.duracion(), r);
  TEST_ASSERT_FLOAT_WITHIN(1e-5, 1.0, r.q.q1);
  TEST_ASSERT_FLOAT_WITHIN(1e-5, 0.5, r.q.q2);
}

void test_recta_practica11() {
  // Parte F de la práctica 11: en T/2, q = (3.93°, 109.47°) y q̇ = (1.842, 0.085) rad/s.
  Trayectoria t;
  t.lineal(brazo, +1, {0.40, 0.10}, {0.0, 0.40}, 0.6, 1.5, 0);
  Referencia r;
  TEST_ASSERT_TRUE(t.evaluar(t.duracion() / 2, r));
  TEST_ASSERT_FLOAT_WITHIN(0.02, 3.93, r.q.q1 * GRADOS);
  TEST_ASSERT_FLOAT_WITHIN(0.02, 109.47, r.q.q2 * GRADOS);
  TEST_ASSERT_FLOAT_WITHIN(2e-3, 1.842, r.dq.q1);
  TEST_ASSERT_FLOAT_WITHIN(2e-3, 0.085, r.dq.q2);
  // Con rapidez constante en XY, q̈ no es cero: debe coincidir con la derivada de q̇.
  Referencia antes, despues;
  const float h = 1e-3;
  t.evaluar(t.duracion() / 2 - h, antes);
  t.evaluar(t.duracion() / 2 + h, despues);
  TEST_ASSERT_FLOAT_WITHIN(0.05, (despues.dq.q1 - antes.dq.q1) / (2 * h), r.ddq.q1);
  TEST_ASSERT_FLOAT_WITHIN(0.05, (despues.dq.q2 - antes.dq.q2) / (2 * h), r.ddq.q2);
}

// --- Dinámica y prealimentación ---

const Dinamica brazo_p11 = {2.0, 1.5, 0.30, 0.25};  // práctica 10 y 11

void test_inercia_base_practica11() {
  TEST_ASSERT_FLOAT_WITHIN(1e-5, 0.33875, brazo_p11.M11(0));            // extendido
  TEST_ASSERT_FLOAT_WITHIN(1e-5, 0.11375, brazo_p11.M11((float)M_PI));  // plegado
}

void test_par_base_solo_inercia_en_reposo() {
  const float tau = brazo_p11.parBase({0, 0}, {0, 0}, {2, 0});
  TEST_ASSERT_FLOAT_WITHIN(1e-5, 2 * 0.33875, tau);
}

void test_pid_suma_prealimentacion() {
  Pid pid;
  pid.kp = 2;
  pid.salida_max = 10;
  TEST_ASSERT_FLOAT_WITHIN(1e-6, 1 + 3, pid.actualizar(0.5, 0, 0.002, 3));
  TEST_ASSERT_EQUAL_FLOAT(10, pid.actualizar(0.5, 0, 0.002, 30));  // satura el total
}

void test_prealimentacion_por_modo() {
  const Referencia r = {{0, 0}, {2, 0}, {5, 0}};  // q̇1 = 2 rad/s, q̈1 = 5 rad/s²
  Prealimentacion ff = {0, 0.5, 0.1, 1.0, 20, 0.01};
  TEST_ASSERT_EQUAL_FLOAT(0, ff.voltaje(brazo_p11, r));
  ff.modo = 1;
  TEST_ASSERT_FLOAT_WITHIN(1e-5, 0.5 * 2 + 0.1 * 5 + 1.0, ff.voltaje(brazo_p11, r));
  ff.modo = 2;
  const float esperado = 0.5 * 2 + 1.0 + 20 * (0.01 + 0.33875) * 5;
  TEST_ASSERT_FLOAT_WITHIN(1e-4, esperado, ff.voltaje(brazo_p11, r));
}

void test_sin_coulomb_en_reposo() {
  const Referencia r = {{0, 0}, {0, 0}, {0, 0}};
  const Prealimentacion ff = {1, 0.5, 0.1, 1.0, 0, 0};
  TEST_ASSERT_EQUAL_FLOAT(0, ff.voltaje(brazo_p11, r));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_inercia_base_practica11);
  RUN_TEST(test_par_base_solo_inercia_en_reposo);
  RUN_TEST(test_pid_suma_prealimentacion);
  RUN_TEST(test_prealimentacion_por_modo);
  RUN_TEST(test_sin_coulomb_en_reposo);
  RUN_TEST(test_inversa_deshace_directa);
  RUN_TEST(test_inversa_fuera_de_alcance);
  RUN_TEST(test_velocidad_con_diferencias_finitas);
  RUN_TEST(test_aceleracion_con_diferencias_finitas);
  RUN_TEST(test_singular_brazo_extendido);
  RUN_TEST(test_perfil_trapezoidal_practica11);
  RUN_TEST(test_perfil_triangular);
  RUN_TEST(test_articular_sincroniza_y_respeta_limites);
  RUN_TEST(test_recta_practica11);
  RUN_TEST(test_pid_proporcional_y_derivativo);
  RUN_TEST(test_pid_satura);
  RUN_TEST(test_pid_antiwindup);
  RUN_TEST(test_derivada_de_una_rampa);
  RUN_TEST(test_derivada_reiniciada_vale_cero);
  RUN_TEST(test_calibracion_servo);
  RUN_TEST(test_calibracion_sin_puntos_no_es_valida);
  return UNITY_END();
}
