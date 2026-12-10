// Pruebas de lib/calculo en la PC: pio test -e pruebas
#include <unity.h>

#include "derivada.h"
#include "pid.h"
#include "servo.h"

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

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_pid_proporcional_y_derivativo);
  RUN_TEST(test_pid_satura);
  RUN_TEST(test_pid_antiwindup);
  RUN_TEST(test_derivada_de_una_rampa);
  RUN_TEST(test_derivada_reiniciada_vale_cero);
  RUN_TEST(test_calibracion_servo);
  RUN_TEST(test_calibracion_sin_puntos_no_es_valida);
  return UNITY_END();
}
