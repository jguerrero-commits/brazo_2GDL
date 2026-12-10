#include "control.h"

#include <Arduino.h>

#include "cinematica.h"
#include "config.h"
#include "derivada.h"
#include "dinamica.h"
#include "hardware.h"
#include "parametros.h"
#include "pid.h"
#include "trayectoria.h"

namespace {

constexpr float GRADOS_POR_RAD = 180.0f / PI;
constexpr float DT = PERIODO_CONTROL_MS / 1000.0f;

enum class Lazo : uint8_t { MANUAL, HOME, POSICION, ENSAYO };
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
  Articular w_ref = {0, 0};  // velocidades de referencia [rad/s]
  Articular a_ref = {0, 0};  // aceleraciones de referencia [rad/s²]
  float pwm_ff = 0;          // parte del PWM que viene de la prealimentación [%]
  bool reiniciar_pid = false;
  Trayectoria trayectoria;
  bool moviendo = false;     // hay una trayectoria en curso
  uint32_t inicio_mov = 0;
};

// Ensayo de identificación. La tarea escribe mientras dura; el protocolo lo
// lee cuando 'listo' indica que terminó.
struct Ensayo {
  int32_t cuentas[MUESTRAS_ENSAYO];
  int n = 0;
  float pwm = 0;
  uint32_t inicio = 0, duracion_ms = 0;
  bool listo = false;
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
Ensayo ensayo;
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

// El brazo hace algo que otra orden de movimiento no debe interrumpir.
bool ocupado() {
  return orden.lazo == Lazo::HOME || orden.lazo == Lazo::ENSAYO || orden.moviendo ||
         (orden.lazo == Lazo::MANUAL && orden.pwm != 0);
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
  if (orden.lazo == Lazo::ENSAYO) return Modo::ENSAYO;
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

// Avanza la referencia por la trayectoria en curso.
void seguirTrayectoria(uint32_t ahora, Avisos& avisos) {
  const float t = (ahora - orden.inicio_mov) / 1000.0f;
  Referencia r;
  if (!orden.trayectoria.evaluar(t, r)) {
    entrarEnFalla(avisos, Evento::TRAYECTORIA);
    return;
  }
  const bool con_codo = !isnan(orden.q2_ref);
  orden.q1_ref = r.q.q1 * GRADOS_POR_RAD;
  if (con_codo) orden.q2_ref = r.q.q2 * GRADOS_POR_RAD;
  orden.w_ref = {r.dq.q1, con_codo ? r.dq.q2 : 0};
  orden.a_ref = {r.ddq.q1, con_codo ? r.ddq.q2 : 0};
  if (t >= orden.trayectoria.duracion()) {
    orden.moviendo = false;
    orden.w_ref = orden.a_ref = {0, 0};
    avisos.agregar(Evento::FIN_MOV);
  }
}

// Voltaje de prealimentación para la referencia actual. Para la dinámica se
// usa el codo deseado o, si no tiene mando, el medido.
float prealimentacion(float q2_medido) {
  const Prealimentacion ff = {int(lroundf(par.ff)), par.k_v, par.k_a, par.v_c, par.c_par, par.J_r};
  const Dinamica dinamica = {par.m1, par.m2, par.L1, par.L2};
  const float q2 = !isnan(orden.q2_ref) ? orden.q2_ref : (isnan(q2_medido) ? 0 : q2_medido);
  const Referencia r = {{orden.q1_ref / GRADOS_POR_RAD, q2 / GRADOS_POR_RAD}, orden.w_ref, orden.a_ref};
  return ff.voltaje(dinamica, r);
}

// Posición: PID de la base en voltios, más la prealimentación; el codo recibe
// su ángulo por la calibración.
void cicloPosicion(uint32_t ahora, float q1, float w1, float q2, Avisos& avisos) {
  if (orden.reiniciar_pid) {
    pid.reiniciar();
    inicioAlejamiento = ahora;
    orden.reiniciar_pid = false;
  }
  if (orden.moviendo) seguirTrayectoria(ahora, avisos);
  pid.kp = par.kp;
  pid.ki = par.ki;
  pid.kd = par.kd;
  pid.salida_max = par.v_fuente * par.pwm_max / 100;

  const float e = (orden.q1_ref - q1) / GRADOS_POR_RAD;  // [rad]
  const float vff = prealimentacion(q2);                   // [V]
  const float v = pid.actualizar(e, orden.w_ref.q1 - w1, DT, vff);
  orden.pwm = 100 * v / par.v_fuente;
  orden.pwm_ff = 100 * vff / par.v_fuente;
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

// Ensayo: PWM constante desde el reposo; se registran las cuentas en cada ciclo.
void cicloEnsayo(uint32_t ahora, int32_t cuentas, float q1) {
  if (ensayo.n < MUESTRAS_ENSAYO) ensayo.cuentas[ensayo.n++] = cuentas;
  orden.pwm = ensayo.pwm;
  const bool fin = ahora - ensayo.inicio >= ensayo.duracion_ms || ensayo.n >= MUESTRAS_ENSAYO ||
                   (orden.cero && empujaFueraDeLimite(q1, orden.pwm));
  if (fin) {
    detenerMotor(ahora);
    orden.lazo = Lazo::MANUAL;
    ensayo.listo = true;
  }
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
    if (orden.lazo == Lazo::ENSAYO) ensayo.listo = true;  // se envía lo registrado
    detenerMotor(ahora);
    orden.servo_us = 0;
    orden.lazo = Lazo::MANUAL;
    orden.moviendo = false;
  }
}

// --- Trayectorias ---

// Condiciones para empezar un movimiento (con el candado tomado).
const char* puedeMover() {
  if (orden.falla) return "brazo en falla: envia PARO";
  if (!orden.cero) return "falta el cero: envia G28";
  if (orden.moviendo) return "hay un movimiento en curso";
  if (ocupado()) return "deten el brazo antes";
  return nullptr;
}

// Punto de partida [°]: la referencia vigente o, fuera de POSICION, lo medido.
// q2 queda en NAN si el servo no está calibrado (con el candado tomado).
void partida(float& q1, float& q2) {
  const bool enPosicion = orden.lazo == Lazo::POSICION;
  q1 = enPosicion ? orden.q1_ref : estado.q1;
  q2 = enPosicion && !isnan(orden.q2_ref) ? orden.q2_ref : estado.q2;
}

// Revisa la trayectoria en puntos repartidos: alcance, límites y velocidad articular.
const char* validar(const Trayectoria& t, bool con_codo) {
  constexpr int MUESTRAS = 50;
  Referencia r, anterior = {};
  for (int k = 0; k <= MUESTRAS; k++) {
    if (!t.evaluar(t.duracion() * k / MUESTRAS, r)) return "la recta sale del alcance del brazo";
    const float q1 = r.q.q1 * GRADOS_POR_RAD, q2 = r.q.q2 * GRADOS_POR_RAD;
    if (q1 < par.q1_min || q1 > par.q1_max) return "pasa fuera de q1_min..q1_max";
    if (con_codo && !q2Alcanzable(q2)) return "pasa fuera del alcance del servo";
    if (fabsf(r.dq.q1) * GRADOS_POR_RAD > 1.05f * par.v1_max ||
        (con_codo && fabsf(r.dq.q2) * GRADOS_POR_RAD > 1.05f * par.v2_max)) {
      return "exige demasiada velocidad articular: baja F o alejate de las singularidades";
    }
    if (k > 0 && fabsf(r.q.q1 - anterior.q.q1) > 0.5f) return "pasa demasiado cerca de la base";
    anterior = r;
  }
  return nullptr;
}

// Arranca una trayectoria ya validada, si mientras tanto nada lo impidió.
// q2_inicio = NAN: el codo no recibe mando.
const char* comenzar(const Trayectoria& t, float q1_inicio, float q2_inicio) {
  portENTER_CRITICAL(&candado);
  const char* error = puedeMover();
  if (!error) {
    if (orden.lazo != Lazo::POSICION) {
      orden.lazo = Lazo::POSICION;
      orden.reiniciar_pid = true;
    }
    orden.trayectoria = t;
    orden.moviendo = true;
    orden.inicio_mov = millis();
    orden.q1_ref = q1_inicio;
    orden.q2_ref = q2_inicio;
  }
  portEXIT_CRITICAL(&candado);
  return error;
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
      case Lazo::POSICION: cicloPosicion(ahora, q1, w1, q2, avisos); break;
      case Lazo::ENSAYO: cicloEnsayo(ahora, cuentas, q1); break;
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
              enPosicion ? orden.q2_ref : NAN, int(lroundf(pot)), home, orden.cero, pwm,
              enPosicion ? orden.pwm_ff : 0, servo, orden.moviendo, modoActual()};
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
    error = "fuera de manual: envia PARO para volver";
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
    error = "fuera de manual: envia PARO para volver";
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
  } else if (ocupado()) {
    error = "deten el brazo antes del home";
  } else {
    orden.lazo = Lazo::HOME;
    orden.etapa = estado.home ? EtapaHome::SALIR : EtapaHome::BUSCAR;
    orden.inicio_etapa = ahora;
    orden.servo_us = 0;
    orden.q2_ref = NAN;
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
  } else if (orden.moviendo) {
    error = "hay un movimiento en curso";
  } else if (ocupado()) {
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
    orden.w_ref = orden.a_ref = {0, 0};
    if (!isnan(q2)) orden.q2_ref = q2;
  }
  portEXIT_CRITICAL(&candado);
  return error;
}

const char* control_mover_articular(float q1_fin, float q2_fin) {
  float q1, q2;
  portENTER_CRITICAL(&candado);
  const char* error = puedeMover();
  partida(q1, q2);
  portEXIT_CRITICAL(&candado);
  if (error) return error;

  if (isnan(q1_fin)) q1_fin = q1;
  if (isnan(q2_fin)) q2_fin = q2;
  const bool con_codo = !isnan(q2_fin);  // sin calibrar, solo se mueve la base
  if (q1_fin < par.q1_min || q1_fin > par.q1_max) return "q1 fuera de q1_min..q1_max";
  if (con_codo && !q2Alcanzable(q2_fin)) {
    return par.servo.valida() ? "q2 fuera del alcance del servo" : "falta calibrar el servo";
  }
  const float r = 1 / GRADOS_POR_RAD;
  Trayectoria t;
  t.articular({q1 * r, con_codo ? q2 * r : 0}, {q1_fin * r, con_codo ? q2_fin * r : 0},
              {par.v1_max * r, par.v2_max * r}, {par.a1_max * r, par.a2_max * r});
  return comenzar(t, q1, con_codo ? q2 : NAN);
}

const char* control_mover_xy(float x, float y, float f, bool recta) {
  float q1, q2;
  portENTER_CRITICAL(&candado);
  const char* error = puedeMover();
  partida(q1, q2);
  portEXIT_CRITICAL(&candado);
  if (error) return error;
  if (isnan(q2)) return "falta calibrar el servo";

  const float r = 1 / GRADOS_POR_RAD;
  const Cinematica cin = {par.L1, par.L2};
  const int codo = signo(par.codo);
  const Articular qa = {q1 * r, q2 * r};
  const Punto pa = cin.directa(qa);
  const Punto pb = {isnan(x) ? pa.x : x / 1000, isnan(y) ? pa.y : y / 1000};
  Articular qb;
  if (!cin.inversa(pb, codo, qb)) return "punto fuera del alcance del brazo";
  qb.q1 = qa.q1 + remainderf(qb.q1 - qa.q1, 2 * (float)PI);  // la vuelta más cercana

  Trayectoria t;
  if (recta) {
    // La recta empieza donde está el brazo: el codo debe estar en la rama elegida.
    Articular qa_rama;
    if (!cin.inversa(pa, codo, qa_rama) || fabsf(qa_rama.q2 - qa.q2) > 2 * r) {
      return "el codo esta en la otra rama: cambia el parametro codo";
    }
    t.lineal(cin, codo, pa, pb, f / 60000, par.a_xy / 1000, qa.q1);
  } else {
    t.articular(qa, qb, {par.v1_max * r, par.v2_max * r}, {par.a1_max * r, par.a2_max * r});
  }
  error = validar(t, true);
  return error ? error : comenzar(t, q1, q2);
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

const char* control_ensayo(float pwm, uint32_t duracion_ms) {
  const uint32_t ahora = millis();
  const char* error = nullptr;
  portENTER_CRITICAL(&candado);
  if (orden.falla) {
    error = "brazo en falla: envia PARO";
  } else if (!orden.cero) {
    error = "falta el cero: envia G28";
  } else if (orden.lazo != Lazo::MANUAL || orden.pwm != 0) {
    error = "deten el brazo antes del ensayo";
  } else if (pwm == 0 || fabsf(pwm) > par.pwm_max) {
    error = "PWM fuera de intervalo";
  } else if (empujaFueraDeLimite(estado.q1, pwm)) {
    error = "limite de la base";
  } else if (ahora - orden.ultimo_paro < PAUSA_INVERSION_MS) {
    error = "espera a que la base se detenga";
  } else {
    orden.lazo = Lazo::ENSAYO;
    orden.servo_us = 0;
    ensayo.n = 0;
    ensayo.pwm = pwm;
    ensayo.inicio = ahora;
    ensayo.duracion_ms = duracion_ms;
    ensayo.listo = false;
  }
  portEXIT_CRITICAL(&candado);
  return error;
}

bool control_ensayo_terminado(const int32_t*& cuentas, int& n) {
  portENTER_CRITICAL(&candado);
  const bool listo = ensayo.listo;
  ensayo.listo = false;
  n = ensayo.n;
  portEXIT_CRITICAL(&candado);
  cuentas = ensayo.cuentas;  // la tarea ya no escribe: el ensayo terminó
  return listo;
}

void control_paro() {
  const uint32_t ahora = millis();
  portENTER_CRITICAL(&candado);
  detenerMotor(ahora);
  orden.servo_us = 0;
  orden.lazo = Lazo::MANUAL;
  orden.falla = false;
  orden.q2_ref = NAN;
  orden.moviendo = false;
  portEXIT_CRITICAL(&candado);
}

const char* texto(Modo m) {
  switch (m) {
    case Modo::APAGADO: return "APAGADO";
    case Modo::MANUAL: return "MANUAL";
    case Modo::HOME: return "HOME";
    case Modo::POSICION: return "POSICION";
    case Modo::ENSAYO: return "ENSAYO";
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
    case Evento::FIN_MOV: return "FIN_MOV movimiento terminado";
    case Evento::TRAYECTORIA: return "TRAYECTORIA la referencia salio del alcance; brazo en falla";
  }
  return "?";
}
