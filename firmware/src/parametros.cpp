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

const char* parametros_fijar(const char* nombre, float valor) {
  for (const auto& d : tabla) {
    if (strcasecmp(nombre, d.nombre) != 0) continue;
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
