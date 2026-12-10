#include "control.h"

#include <Arduino.h>

#include "config.h"
#include "derivada.h"
#include "hardware.h"
#include "parametros.h"
#include "pid.h"

namespace {

constexpr float GRADOS_POR_RAD = 180.0f / PI;
constexpr float DT = PERIODO_CONTROL_MS / 1000.0f;

enum class Lazo : uint8_t { MANUAL, HOME, POSICION };
enum class EtapaHome : uint8_t { SALIR, PAUSA, BUSCAR };

// Lo que comparten la tarea de control y las órdenes, protegido por el candado.
struct Orden {
  Lazo lazo = Lazo::MANUAL;
  bool falla = false;
  bool cero = false;
  bool pedir_cero = false;   // la tarea fija el cero en el siguiente ciclo
  float pwm = 0;             // [%]; en HOME y POSICION lo calcula la tarea
  uint32_t fin_pwm = 0;      // en MANUAL, la orden PWM caduca en este instante
  int servo_us = 0;          // [µs]; 0 = sin pulsos
  uint32_t fin_servo = 0;
  int ultimo_sentido = 0;    // para la pausa antes de invertir
  uint32_t ultimo_paro = 0;
  EtapaHome etapa = EtapaHome::SALIR;
  uint32_t inicio_etapa = 0;
  float q1_ref = 0;          // [°]
  float q2_ref = NAN;        // [°]; NAN = el servo no tiene mando
  bool reiniciar_pid = false;
};

// Eventos detectados durante un ciclo; se envían al terminar.
struct Avisos {
  Evento lista[6];
  int n = 0;
  void agregar(Evento e) {
    if (n < 6) lista[n++] = e;
  }
};

portMUX_TYPE candado = portMUX_INITIALIZER_UNLOCKED;
Orden orden;
Estado estado = {};
QueueHandle_t eventos;

// Estado propio de la tarea de control.
DerivadaVentana<VENTANA_VELOCIDAD> derivada;
Pid pid;
uint32_t ultimoMovimiento = 0, inicioAlejamiento = 0;
int32_t cuentasMovimiento = 0;

int signo(float x) { return (x > 0) - (x < 0); }
bool vencido(uint32_t ahora, uint32_t fin) { return int32_t(ahora - fin) >= 0; }

bool empujaFueraDeLimite(float q1, float pwm) {
  return (pwm > 0 && q1 >= par.q1_max) || (pwm < 0 && q1 <= par.q1_min);
}

// q2 se puede mandar si la calibración es válida y el pulso queda en servo_min..servo_max.
bool q2Alcanzable(float q2) {
  if (!par.servo.valida()) return false;
  const float us = par.servo.pulso(q2);
  return us >= par.servo_min && us <= par.servo_max;
}

// --- Funciones que se usan con el candado tomado ---

void detenerMotor(uint32_t ahora) {
  if (orden.pwm != 0) orden.ultimo_paro = ahora;
  orden.pwm = 0;
}

void entrarEnFalla(Avisos& avisos, Evento e) {
  if (orden.falla) return;
  orden.falla = true;
  avisos.agregar(e);
}

Modo modoActual() {
  if (orden.falla) return Modo::FALLA;
  if (orden.lazo == Lazo::HOME) return Modo::HOME;
  if (orden.lazo == Lazo::POSICION) return Modo::POSICION;
  return (orden.pwm != 0 || orden.servo_us != 0) ? Modo::MANUAL : Modo::APAGADO;
}

// Manual: las órdenes caducan solas y los límites detienen la base.
void cicloManual(uint32_t ahora, float q1, Avisos& avisos) {
  if (orden.pwm != 0 && vencido(ahora, orden.fin_pwm)) {
    detenerMotor(ahora);
    avisos.agregar(Evento::TIEMPO_MOTOR);
  }
  if (orden.servo_us != 0 && vencido(ahora, orden.fin_servo)) {
    orden.servo_us = 0;
    avisos.agregar(Evento::TIEMPO_SERVO);
  }
  if (orden.cero && empujaFueraDeLimite(q1, orden.pwm)) {
    detenerMotor(ahora);
    avisos.agregar(Evento::LIMITE);
  }
}

// Home: si ya está sobre la pestaña sale de ella, espera y la busca siempre
// en el mismo sentido, para que el cero sea repetible.
void cicloHome(uint32_t ahora, bool home, Avisos& avisos) {
  const float sentido = signo(par.home_sentido);
  switch (orden.etapa) {
    case EtapaHome::SALIR:
      orden.pwm = -sentido * par.home_pwm;
      if (!home) {
        detenerMotor(ahora);
        orden.etapa = EtapaHome::PAUSA;
        orden.inicio_etapa = ahora;
      }
      break;
    case EtapaHome::PAUSA:
      if (ahora - orden.inicio_etapa >= PAUSA_INVERSION_MS) {
        orden.etapa = EtapaHome::BUSCAR;
        orden.inicio_etapa = ahora;
      }
      break;
    case EtapaHome::BUSCAR:
      orden.pwm = sentido * par.home_pwm;
      if (home) {
        detenerMotor(ahora);
        orden.lazo = Lazo::MANUAL;
        orden.pedir_cero = true;
        avisos.agregar(Evento::HOME_OK);
        return;
      }
      break;
  }
  if (ahora - orden.inicio_etapa > HOME_MAX_MS) entrarEnFalla(avisos, Evento::HOME_TIEMPO);
}

// Posición: PID de la base en voltios; el codo recibe su ángulo por la calibración.
void cicloPosicion(uint32_t ahora, float q1, float w1, Avisos& avisos) {
  if (orden.reiniciar_pid) {
    pid.reiniciar();
    inicioAlejamiento = ahora;
    orden.reiniciar_pid = false;
  }
  pid.kp = par.kp;
  pid.ki = par.ki;
  pid.kd = par.kd;
  pid.salida_max = par.v_fuente * par.pwm_max / 100;

  const float e = (orden.q1_ref - q1) / GRADOS_POR_RAD;  // [rad]
  const float v = pid.actualizar(e, -w1, DT);             // [V]
  orden.pwm = 100 * v / par.v_fuente;
  orden.servo_us = isnan(orden.q2_ref)
                       ? 0
                       : lroundf(constrain(par.servo.pulso(orden.q2_ref), par.servo_min, par.servo_max));

  if (q1 > par.q1_max + MARGEN_LIMITE || q1 < par.q1_min - MARGEN_LIMITE) {
    entrarEnFalla(avisos, Evento::LIMITE);
  }
  // Si el motor se aleja de la referencia, el sentido del motor o del encoder está al revés.
  const bool alejandose = fabsf(e) * GRADOS_POR_RAD > ALEJAMIENTO_GRADOS && e * w1 < 0 &&
                          fabsf(w1) > ALEJAMIENTO_RAD_S;
  if (!alejandose) inicioAlejamiento = ahora;
  else if (ahora - inicioAlejamiento >= ALEJAMIENTO_MS) entrarEnFalla(avisos, Evento::SENTIDO);
}

// Reglas que valen en todos los modos.
void reglasComunes(uint32_t ahora, int32_t cuentas, Avisos& avisos) {
  // Atasco: PWM alto (o buscando el home) sin que cambien las cuentas.
  const bool vigilar =
      orden.pwm != 0 && (fabsf(orden.pwm) >= ATASCO_PWM || orden.lazo == Lazo::HOME);
  if (!vigilar || cuentas != cuentasMovimiento) {
    cuentasMovimiento = cuentas;
    ultimoMovimiento = ahora;
  } else if (ahora - ultimoMovimiento >= ATASCO_MS) {
    entrarEnFalla(avisos, Evento::ATASCO);
  }
  if (abs(cuentas) > CUENTAS_MAX) entrarEnFalla(avisos, Evento::ENCODER);
  if (orden.falla) {
    detenerMotor(ahora);
    orden.servo_us = 0;
    orden.lazo = Lazo::MANUAL;
  }
}

void tareaControl(void*) {
  TickType_t siguiente = xTaskGetTickCount();
  uint32_t ciclo = 0;
  float pot = NAN;

  for (;;) {
    vTaskDelayUntil(&siguiente, pdMS_TO_TICKS(PERIODO_CONTROL_MS));

    // 1. Sensores.
    const uint32_t ahora = millis();
    const int32_t cuentas = signo(par.sentido_encoder) * hw::cuentas();
    const float q1 = cuentas * 360.0f / par.cuentas_vuelta;         // [°]
    const float w1 = derivada.actualizar(q1 / GRADOS_POR_RAD, DT);  // [rad/s]
    const bool home = hw::home();
    if (ciclo++ % DIVISOR_POT == 0) {
      const float leido = hw::pot_mV();
      pot = isnan(pot) ? leido : pot + FILTRO_POT * (leido - pot);
    }
    const float q2 = par.servo.valida() ? par.servo.angulo(pot) : NAN;

    // 2. Mando según el modo y reglas de seguridad.
    Avisos avisos;
    portENTER_CRITICAL(&candado);
    switch (orden.lazo) {
      case Lazo::MANUAL: cicloManual(ahora, q1, avisos); break;
      case Lazo::HOME: cicloHome(ahora, home, avisos); break;
      case Lazo::POSICION: cicloPosicion(ahora, q1, w1, avisos); break;
    }
    reglasComunes(ahora, cuentas, avisos);
    const bool fijarCero = orden.pedir_cero;
    if (fijarCero) {
      orden.pedir_cero = false;
      orden.cero = true;
    }
    const bool enPosicion = orden.lazo == Lazo::POSICION;
    const float pwm = orden.pwm;
    const int servo = orden.servo_us;
    estado = {ahora, cuentas, q1, enPosicion ? orden.q1_ref : NAN, w1 * GRADOS_POR_RAD, q2,
              enPosicion ? orden.q2_ref : NAN, int(lroundf(pot)), home, orden.cero, pwm, servo,
              modoActual()};
    portEXIT_CRITICAL(&candado);

    // 3. Actuadores y avisos (fuera del candado).
    hw::motor(signo(par.sentido_motor) * pwm);
    hw::servo(servo);
    if (fijarCero) {
      hw::ponerCero();
      derivada.reiniciar(0);
    }
    for (int i = 0; i < avisos.n; i++) xQueueSend(eventos, &avisos.lista[i], 0);
  }
}

}  // namespace

void control_iniciar() {
  eventos = xQueueCreate(8, sizeof(Evento));
  // Núcleo 1 y prioridad alta: el loop() de Arduino (prioridad 1) no la retrasa.
  xTaskCreatePinnedToCore(tareaControl, "control", 4096, nullptr, 20, nullptr, 1);
}

Estado control_estado() {
  portENTER_CRITICAL(&candado);
  const Estado copia = estado;
  portEXIT_CRITICAL(&candado);
  return copia;
}

bool control_evento(Evento& e) { return xQueueReceive(eventos, &e, 0) == pdTRUE; }

bool control_en_movimiento() {
  portENTER_CRITICAL(&candado);
  const bool si = orden.lazo != Lazo::MANUAL || orden.pwm != 0;
  portEXIT_CRITICAL(&candado);
  return si;
}

const char* control_pwm(float pwm, uint32_t duracion_ms) {
  const uint32_t ahora = millis();
  const int sentido = signo(pwm);
  const char* error = nullptr;
  portENTER_CRITICAL(&candado);
  if (sentido == 0) {
    if (orden.lazo == Lazo::MANUAL) detenerMotor(ahora);  // detener siempre se acepta
  } else if (orden.falla) {
    error = "brazo en falla: envia PARO";
  } else if (orden.lazo != Lazo::MANUAL) {
    error = "en HOME o POSICION: envia PARO para volver a manual";
  } else if (fabsf(pwm) > par.pwm_max) {
    error = "PWM mayor que pwm_max";
  } else if (orden.cero && empujaFueraDeLimite(estado.q1, pwm)) {
    error = "limite de la base";
  } else if (orden.pwm != 0 && sentido != signo(orden.pwm)) {
    detenerMotor(ahora);  // protege el reductor de una inversión brusca
    error = "motor detenido antes de invertir";
  } else if (orden.pwm == 0 && orden.ultimo_sentido != 0 && sentido != orden.ultimo_sentido &&
             ahora - orden.ultimo_paro < PAUSA_INVERSION_MS) {
    error = "espera antes de invertir";
  } else {
    orden.pwm = pwm;
    orden.fin_pwm = ahora + duracion_ms;
    orden.ultimo_sentido = sentido;
  }
  portEXIT_CRITICAL(&candado);
  return error;
}

const char* control_servo(int us, uint32_t duracion_ms) {
  const uint32_t ahora = millis();
  const char* error = nullptr;
  portENTER_CRITICAL(&candado);
  if (us == 0) {
    if (orden.lazo == Lazo::MANUAL) orden.servo_us = 0;  // quitar los pulsos siempre se acepta
  } else if (orden.falla) {
    error = "brazo en falla: envia PARO";
  } else if (orden.lazo != Lazo::MANUAL) {
    error = "en HOME o POSICION: envia PARO para volver a manual";
  } else if (us < par.servo_min || us > par.servo_max) {
    error = "pulso fuera de servo_min..servo_max";
  } else {
    orden.servo_us = us;
    orden.fin_servo = ahora + duracion_ms;
  }
  portEXIT_CRITICAL(&candado);
  return error;
}

const char* control_cero() {
  const char* error = nullptr;
  portENTER_CRITICAL(&candado);
  if (orden.lazo != Lazo::MANUAL || orden.pwm != 0 || !estado.home) {
    error = "deten la base sobre el home para fijar el cero";
  } else {
    orden.pedir_cero = true;
  }
  portEXIT_CRITICAL(&candado);
  return error;
}

const char* control_home() {
  const uint32_t ahora = millis();
  const char* error = nullptr;
  portENTER_CRITICAL(&candado);
  if (orden.falla) {
    error = "brazo en falla: envia PARO";
  } else if (orden.lazo != Lazo::MANUAL || orden.pwm != 0) {
    error = "deten el brazo (PARO) antes del home";
  } else {
    orden.lazo = Lazo::HOME;
    orden.etapa = estado.home ? EtapaHome::SALIR : EtapaHome::BUSCAR;
    orden.inicio_etapa = ahora;
    orden.servo_us = 0;
  }
  portEXIT_CRITICAL(&candado);
  return error;
}

const char* control_posicion(float q1, float q2) {
  const char* error = nullptr;
  portENTER_CRITICAL(&candado);
  if (orden.falla) {
    error = "brazo en falla: envia PARO";
  } else if (!orden.cero) {
    error = "falta el cero: envia G28";
  } else if (orden.lazo == Lazo::HOME || (orden.lazo == Lazo::MANUAL && orden.pwm != 0)) {
    error = "deten el brazo antes";
  } else if (q1 < par.q1_min || q1 > par.q1_max) {
    error = "q1 fuera de q1_min..q1_max";
  } else if (!isnan(q2) && !q2Alcanzable(q2)) {
    error = par.servo.valida() ? "q2 fuera del alcance del servo" : "falta calibrar el servo";
  } else {
    if (orden.lazo != Lazo::POSICION) {
      orden.lazo = Lazo::POSICION;
      orden.reiniciar_pid = true;
      orden.q2_ref = NAN;
    }
    orden.q1_ref = q1;
    if (!isnan(q2)) orden.q2_ref = q2;
  }
  portEXIT_CRITICAL(&candado);
  return error;
}

const char* control_calibrar(char punto, float q2) {
  const char* error = nullptr;
  portENTER_CRITICAL(&candado);
  if (orden.lazo != Lazo::MANUAL || orden.servo_us == 0) {
    error = "manten el servo con SERVO en la posicion medida";
  } else if (q2 < -180 || q2 > 180) {
    error = "angulo fuera de -180..180";
  } else {
    CalibracionServo& c = par.servo;
    const float us = orden.servo_us;
    const float mv = estado.pot_mV;
    if (punto == 'A') {
      c.q_a = q2; c.us_a = us; c.mv_a = mv;
    } else {
      c.q_b = q2; c.us_b = us; c.mv_b = mv;
    }
  }
  portEXIT_CRITICAL(&candado);
  return error;
}

void control_paro() {
  const uint32_t ahora = millis();
  portENTER_CRITICAL(&candado);
  detenerMotor(ahora);
  orden.servo_us = 0;
  orden.lazo = Lazo::MANUAL;
  orden.falla = false;
  orden.q2_ref = NAN;
  portEXIT_CRITICAL(&candado);
}

const char* texto(Modo m) {
  switch (m) {
    case Modo::APAGADO: return "APAGADO";
    case Modo::MANUAL: return "MANUAL";
    case Modo::HOME: return "HOME";
    case Modo::POSICION: return "POSICION";
    case Modo::FALLA: return "FALLA";
  }
  return "?";
}

const char* texto(Evento e) {
  switch (e) {
    case Evento::TIEMPO_MOTOR: return "TIEMPO_MOTOR la orden PWM caduco";
    case Evento::TIEMPO_SERVO: return "TIEMPO_SERVO la orden SERVO caduco";
    case Evento::LIMITE: return "LIMITE la base llego a q1_min o q1_max";
    case Evento::ATASCO: return "ATASCO PWM alto sin movimiento del encoder; brazo en falla";
    case Evento::ENCODER: return "ENCODER cuentas fuera de intervalo; brazo en falla";
    case Evento::HOME_OK: return "HOME_OK cero fijado en el home";
    case Evento::HOME_TIEMPO: return "HOME_TIEMPO no se encontro el home; brazo en falla";
    case Evento::SENTIDO:
      return "SENTIDO el motor se aleja de la referencia: revisar sentido_motor y "
             "sentido_encoder; brazo en falla";
  }
  return "?";
}
