// control.h: tarea de tiempo real (500 Hz) con la lógica de mando y de seguridad.
// Las órdenes llegan desde el protocolo; la tarea es la única que toca los
// actuadores.
#pragma once
#include <stdint.h>

enum class Modo : uint8_t { APAGADO, MANUAL, HOME, POSICION, ENSAYO, FALLA };
enum class Evento : uint8_t {
  TIEMPO_MOTOR, TIEMPO_SERVO, LIMITE, ATASCO, ENCODER, HOME_OK, HOME_TIEMPO, SENTIDO,
  FIN_MOV, TRAYECTORIA
};

struct Estado {
  uint32_t ms;      // instante de la muestra [ms]
  int32_t cuentas;  // encoder de la base
  float q1;         // ángulo de la base respecto al cero [°]
  float q1_ref;     // referencia de la base [°]; NAN fuera de POSICION
  float w1;         // velocidad de la base [°/s]
  float q2;         // ángulo del codo medido con el potenciómetro [°]; NAN sin calibrar
  float q2_ref;     // referencia del codo [°]; NAN si el servo no tiene mando
  int pot_mV;       // potenciómetro del codo, filtrado, en el pin del ADC [mV]
  bool home;        // pestaña de home detectada
  bool cero;        // el cero ya se fijó: límites de la base activos
  float pwm;        // PWM aplicado a la base [%]
  float pwm_ff;     // parte del PWM que viene de la prealimentación [%]
  int servo_us;     // pulso aplicado al servo [µs]; 0 = sin pulsos
  bool mov;         // hay una trayectoria (G0 o G1) en curso
  Modo modo;
};

void control_iniciar();
Estado control_estado();
bool control_evento(Evento& e);  // true si había un evento pendiente
bool control_en_movimiento();    // la base tiene mando (manual, home o posición)

// Órdenes: devuelven nullptr si se aceptan, o el motivo del rechazo.
const char* control_pwm(float pwm, uint32_t duracion_ms);
const char* control_servo(int us, uint32_t duracion_ms);
const char* control_cero();
const char* control_home();
const char* control_posicion(float q1, float q2);  // escalón [°]; q2 = NAN: el codo no cambia
const char* control_calibrar(char punto, float q2);  // punto 'A' o 'B'
// Trayectorias. Un eje en NAN conserva su valor actual.
const char* control_mover_articular(float q1, float q2);  // G0 A B [°]
// G0 X Y (interpolación articular) o G1 X Y F (recta): [mm], f [mm/min].
const char* control_mover_xy(float x, float y, float f, bool recta);
// Ensayo de identificación: escalón de PWM desde el reposo, registrado a 500 Hz.
const char* control_ensayo(float pwm, uint32_t duracion_ms);
// true una sola vez cuando el ensayo terminó; cuentas[k] corresponde a t = k·2 ms.
bool control_ensayo_terminado(const int32_t*& cuentas, int& n);
void control_paro();  // apaga todo, vuelve a manual y borra la falla

const char* texto(Modo m);
const char* texto(Evento e);
