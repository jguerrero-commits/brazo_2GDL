// control.h: tarea de tiempo real (500 Hz) con la lógica de mando y de seguridad.
// Las órdenes llegan desde el protocolo; la tarea es la única que toca los
// actuadores.
#pragma once
#include <stdint.h>

enum class Modo : uint8_t { APAGADO, MANUAL, FALLA };
enum class Evento : uint8_t { TIEMPO_MOTOR, TIEMPO_SERVO, LIMITE, ATASCO, ENCODER };

struct Estado {
  uint32_t ms;      // instante de la muestra [ms]
  int32_t cuentas;  // encoder de la base
  float q1;         // ángulo de la base respecto al cero [°]
  int pot_mV;       // potenciómetro del codo, en el pin del ADC [mV]
  bool home;        // pestaña de home detectada
  bool cero;        // el cero ya se fijó: límites de la base activos
  float pwm;        // PWM aplicado a la base [%]
  int servo_us;     // pulso aplicado al servo [µs]; 0 = sin pulsos
  Modo modo;
};

void control_iniciar();
Estado control_estado();
bool control_evento(Evento& e);  // true si había un evento pendiente

// Órdenes: devuelven nullptr si se aceptan, o el motivo del rechazo.
const char* control_pwm(float pwm, uint32_t duracion_ms);
const char* control_servo(int us, uint32_t duracion_ms);
const char* control_cero();
void control_paro();  // apaga todo y borra la falla

const char* texto(Modo m);
const char* texto(Evento e);
