#include "control.h"

#include <Arduino.h>

#include "config.h"
#include "hardware.h"
#include "parametros.h"

namespace {

// Lo que comparten la tarea de control y las órdenes, protegido por el candado.
struct Orden {
  float pwm = 0;            // [%]; 0 = motor libre
  uint32_t fin_pwm = 0;     // la orden PWM caduca en este instante
  int servo_us = 0;         // [µs]; 0 = sin pulsos
  uint32_t fin_servo = 0;
  bool falla = false;
  bool cero = false;
  int ultimo_sentido = 0;   // para la pausa antes de invertir
  uint32_t ultimo_paro = 0;
};

portMUX_TYPE candado = portMUX_INITIALIZER_UNLOCKED;
Orden orden;
Estado estado = {};
QueueHandle_t eventos;

int signo(float x) { return (x > 0) - (x < 0); }
bool vencido(uint32_t ahora, uint32_t fin) { return int32_t(ahora - fin) >= 0; }

bool empujaFueraDeLimite(float q1, float pwm) {
  return (pwm > 0 && q1 >= par.q1_max) || (pwm < 0 && q1 <= par.q1_min);
}

// Usar siempre con el candado tomado.
void detenerMotor(uint32_t ahora) {
  if (orden.pwm != 0) orden.ultimo_paro = ahora;
  orden.pwm = 0;
}

void tareaControl(void*) {
  TickType_t siguiente = xTaskGetTickCount();
  uint32_t ciclo = 0, ultimoMovimiento = 0;
  int32_t cuentasMovimiento = 0;
  int pot = 0;

  for (;;) {
    vTaskDelayUntil(&siguiente, pdMS_TO_TICKS(PERIODO_CONTROL_MS));

    // 1. Sensores.
    const uint32_t ahora = millis();
    const int32_t cuentas = signo(par.sentido_encoder) * hw::cuentas();
    const float q1 = cuentas * 360.0f / par.cuentas_vuelta;
    const bool home = hw::home();
    if (ciclo++ % DIVISOR_POT == 0) pot = hw::pot_mV();

    // 2. Reglas de seguridad sobre las órdenes vigentes.
    Evento nuevos[5];
    int n = 0;
    portENTER_CRITICAL(&candado);
    if (orden.pwm != 0 && vencido(ahora, orden.fin_pwm)) {
      detenerMotor(ahora);
      nuevos[n++] = Evento::TIEMPO_MOTOR;
    }
    if (orden.servo_us != 0 && vencido(ahora, orden.fin_servo)) {
      orden.servo_us = 0;
      nuevos[n++] = Evento::TIEMPO_SERVO;
    }
    if (orden.cero && empujaFueraDeLimite(q1, orden.pwm)) {
      detenerMotor(ahora);
      nuevos[n++] = Evento::LIMITE;
    }
    // Atasco: PWM alto y las cuentas no cambian.
    if (fabsf(orden.pwm) < ATASCO_PWM || cuentas != cuentasMovimiento) {
      cuentasMovimiento = cuentas;
      ultimoMovimiento = ahora;
    } else if (ahora - ultimoMovimiento >= ATASCO_MS) {
      orden.falla = true;
      nuevos[n++] = Evento::ATASCO;
    }
    if (abs(cuentas) > CUENTAS_MAX && !orden.falla) {
      orden.falla = true;
      nuevos[n++] = Evento::ENCODER;
    }
    if (orden.falla) {
      detenerMotor(ahora);
      orden.servo_us = 0;
    }
    const float pwm = orden.pwm;
    const int servo = orden.servo_us;
    const Modo modo = orden.falla                   ? Modo::FALLA
                      : (pwm != 0 || servo != 0)    ? Modo::MANUAL
                                                    : Modo::APAGADO;
    estado = {ahora, cuentas, q1, pot, home, orden.cero, pwm, servo, modo};
    portEXIT_CRITICAL(&candado);

    // 3. Actuadores y avisos (fuera del candado).
    hw::motor(signo(par.sentido_motor) * pwm);
    hw::servo(servo);
    for (int i = 0; i < n; i++) xQueueSend(eventos, &nuevos[i], 0);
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

const char* control_pwm(float pwm, uint32_t duracion_ms) {
  const uint32_t ahora = millis();
  const int sentido = signo(pwm);
  const char* error = nullptr;
  portENTER_CRITICAL(&candado);
  if (sentido == 0) {
    detenerMotor(ahora);  // detener siempre se acepta
  } else if (orden.falla) {
    error = "brazo en falla: envia PARO";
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
    orden.servo_us = 0;  // quitar los pulsos siempre se acepta
  } else if (orden.falla) {
    error = "brazo en falla: envia PARO";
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
  portENTER_CRITICAL(&candado);
  const bool permitido = orden.pwm == 0 && estado.home;
  portEXIT_CRITICAL(&candado);
  if (!permitido) return "deten la base sobre el home para fijar el cero";
  hw::ponerCero();
  portENTER_CRITICAL(&candado);
  orden.cero = true;
  portEXIT_CRITICAL(&candado);
  return nullptr;
}

void control_paro() {
  const uint32_t ahora = millis();
  portENTER_CRITICAL(&candado);
  detenerMotor(ahora);
  orden.servo_us = 0;
  orden.falla = false;
  portEXIT_CRITICAL(&candado);
}

const char* texto(Modo m) {
  switch (m) {
    case Modo::APAGADO: return "APAGADO";
    case Modo::MANUAL: return "MANUAL";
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
  }
  return "?";
}
