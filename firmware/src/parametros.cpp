#include "parametros.h"

#include <Preferences.h>
#include <strings.h>

Parametros par;

namespace {

struct Definicion {
  const char* nombre;  // también es la clave en la flash (máximo 15 caracteres)
  float* valor;
  float defecto, minimo, maximo;
  bool signo;          // true: solo admite +1 o -1
  bool en_marcha;      // true: se puede cambiar con el brazo en movimiento
};

const Definicion tabla[] = {
    // Con ambos en +1: PWM positivo hace crecer las cuentas (firmware anterior).
    {"sentido_motor", &par.sentido_motor, 1, -1, 1, true},
    {"sentido_encoder", &par.sentido_encoder, 1, -1, 1, true},
    // 313 cuentas por 180° medidas en el brazo.
    {"cuentas_vuelta", &par.cuentas_vuelta, 626, 10, 100000},
    {"q1_min", &par.q1_min, -180, -360, 360},
    {"q1_max", &par.q1_max, 180, -360, 360},
    {"pwm_max", &par.pwm_max, 100, 0, 100},
    // Intervalo del servo ya probado con la interfaz anterior.
    {"servo_min", &par.servo_min, 1450, 1000, 2000},
    {"servo_max", &par.servo_max, 1550, 1000, 2000},
    {"L1", &par.L1, 0.08, 0.01, 1},
    {"L2", &par.L2, 0.08, 0.01, 1},
    {"m1", &par.m1, 0.2, 0, 5},
    {"m2", &par.m2, 0.2, 0, 5},
    // Ganancias iniciales conservadoras: ajustarlas con el brazo.
    {"kp", &par.kp, 30, 0, 1000, false, true},
    {"ki", &par.ki, 0, 0, 1000, false, true},
    {"kd", &par.kd, 0.5, 0, 100, false, true},
    // Alimentación del L298N menos su caída (unos 2 V).
    {"v_fuente", &par.v_fuente, 10, 1, 36},
    {"home_sentido", &par.home_sentido, -1, -1, 1, true},
    {"home_pwm", &par.home_pwm, 35, 5, 100},
    // Sin calibrar: puntos iguales, q2 no se puede medir ni mandar.
    {"cal_q_a", &par.servo.q_a, 0, -180, 180},
    {"cal_us_a", &par.servo.us_a, 1500, 1000, 2000},
    {"cal_mv_a", &par.servo.mv_a, 0, 0, 3300},
    {"cal_q_b", &par.servo.q_b, 0, -180, 180},
    {"cal_us_b", &par.servo.us_b, 1500, 1000, 2000},
    {"cal_mv_b", &par.servo.mv_b, 0, 0, 3300},
    {"v1_max", &par.v1_max, 90, 1, 720},
    {"a1_max", &par.a1_max, 180, 1, 5000},
    {"v2_max", &par.v2_max, 60, 1, 720},
    {"a2_max", &par.a2_max, 120, 1, 5000},
    {"f_defecto", &par.f_defecto, 1200, 1, 30000},
    {"a_xy", &par.a_xy, 100, 1, 10000},
    {"codo", &par.codo, 1, -1, 1, true},
    // Prealimentación: los valores salen de la identificación (EXP).
    {"ff", &par.ff, 0, 0, 2, false, true},
    {"k_v", &par.k_v, 0, 0, 100, false, true},
    {"k_a", &par.k_a, 0, 0, 100, false, true},
    {"v_c", &par.v_c, 0, 0, 36, false, true},
    {"c_par", &par.c_par, 0, 0, 10000, false, true},
    {"J_r", &par.J_r, 0, 0, 10, false, true},
};

bool coherentes() { return par.q1_min < par.q1_max && par.servo_min < par.servo_max; }

bool admisible(const Definicion& d, float v) {
  if (d.signo) return v == 1 || v == -1;
  return v >= d.minimo && v <= d.maximo;
}

}  // namespace

void parametros_cargar() {
  Preferences flash;
  flash.begin("brazo", false);
  for (const auto& d : tabla) {
    const float v = flash.getFloat(d.nombre, d.defecto);
    *d.valor = admisible(d, v) ? v : d.defecto;
  }
  flash.end();
  if (!coherentes()) {
    for (const auto& d : tabla) *d.valor = d.defecto;
  }
}

bool parametros_guardar() {
  Preferences flash;
  if (!flash.begin("brazo", false)) return false;
  bool ok = true;
  for (const auto& d : tabla) ok &= flash.putFloat(d.nombre, *d.valor) == sizeof(float);
  flash.end();
  return ok;
}

const char* parametros_fijar(const char* nombre, float valor, bool en_movimiento) {
  for (const auto& d : tabla) {
    if (strcasecmp(nombre, d.nombre) != 0) continue;
    if (en_movimiento && !d.en_marcha) return "deten el brazo para cambiar este parametro";
    if (!admisible(d, valor)) return d.signo ? "solo admite 1 o -1" : "valor fuera de intervalo";
    const float anterior = *d.valor;
    *d.valor = valor;
    if (!coherentes()) {
      *d.valor = anterior;
      return "cada minimo debe ser menor que su maximo";
    }
    return nullptr;
  }
  return "parametro desconocido";
}

void parametros_listar(Print& salida) {
  for (const auto& d : tabla) {
    salida.printf("PAR %s %g [%g, %g]\n", d.nombre, *d.valor, d.minimo, d.maximo);
  }
}
