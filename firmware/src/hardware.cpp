#include "hardware.h"

#include <Arduino.h>
#include <driver/pcnt.h>

#include "config.h"

namespace hw {

namespace {

int sentidoMotor = 0;

// El encoder se cuenta con el periférico PCNT, por hardware y sin
// interrupciones, en cuadratura x4. Cada canal cuenta los flancos de una
// señal y usa el nivel de la otra para decidir el sentido. Los modos dan el
// mismo signo que el firmware anterior: con PWM positivo las cuentas crecen.
void iniciarEncoder() {
  pcnt_config_t c = {};
  c.unit = PCNT_UNIT_0;
  c.counter_h_lim = INT16_MAX;
  c.counter_l_lim = INT16_MIN;
  c.hctrl_mode = PCNT_MODE_KEEP;     // la otra señal en alto: sentido tal cual
  c.lctrl_mode = PCNT_MODE_REVERSE;  // la otra señal en bajo: sentido invertido

  c.channel = PCNT_CHANNEL_0;        // flancos de A
  c.pulse_gpio_num = PIN_ENC_A;
  c.ctrl_gpio_num = PIN_ENC_B;
  c.pos_mode = PCNT_COUNT_INC;
  c.neg_mode = PCNT_COUNT_DEC;
  pcnt_unit_config(&c);

  c.channel = PCNT_CHANNEL_1;        // flancos de B
  c.pulse_gpio_num = PIN_ENC_B;
  c.ctrl_gpio_num = PIN_ENC_A;
  c.pos_mode = PCNT_COUNT_DEC;
  c.neg_mode = PCNT_COUNT_INC;
  pcnt_unit_config(&c);

  pcnt_set_filter_value(PCNT_UNIT_0, 100);  // ignora pulsos de menos de 1.25 µs
  pcnt_filter_enable(PCNT_UNIT_0);
  pcnt_counter_pause(PCNT_UNIT_0);
  pcnt_counter_clear(PCNT_UNIT_0);
  pcnt_counter_resume(PCNT_UNIT_0);
}

}  // namespace

bool iniciar() {
  // Salidas en estado seguro antes de configurar el PWM.
  for (uint8_t pin : {PIN_ENA, PIN_IN1, PIN_IN2, PIN_SERVO}) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
  }
  if (!ledcSetup(CANAL_MOTOR, MOTOR_PWM_HZ, MOTOR_PWM_BITS)) return false;
  ledcAttachPin(PIN_ENA, CANAL_MOTOR);
  ledcWrite(CANAL_MOTOR, 0);
  if (!ledcSetup(CANAL_SERVO, SERVO_PWM_HZ, SERVO_PWM_BITS)) return false;
  ledcAttachPin(PIN_SERVO, CANAL_SERVO);
  ledcWrite(CANAL_SERVO, 0);

  pinMode(PIN_HOME, INPUT);
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_POT, ADC_11db);
  iniciarEncoder();
  return true;
}

int32_t cuentas() {
  int16_t valor = 0;
  pcnt_get_counter_value(PCNT_UNIT_0, &valor);
  return valor;
}

void ponerCero() { pcnt_counter_clear(PCNT_UNIT_0); }

void motor(float pwm) {
  pwm = constrain(pwm, -100.0f, 100.0f);
  const int sentido = (pwm > 0) - (pwm < 0);
  if (sentido != sentidoMotor) {
    ledcWrite(CANAL_MOTOR, 0);
    // En el firmware anterior, IN1 = LOW, IN2 = HIGH hacía crecer las cuentas.
    // Si en el brazo no es así, se corrige con los parámetros de sentido.
    // Con IN1 = IN2 = LOW y ENA en 0 el L298N deja el motor libre.
    digitalWrite(PIN_IN1, sentido < 0 ? HIGH : LOW);
    digitalWrite(PIN_IN2, sentido > 0 ? HIGH : LOW);
    sentidoMotor = sentido;
  }
  const float maximo = (1 << MOTOR_PWM_BITS) - 1;
  ledcWrite(CANAL_MOTOR, lroundf(fabsf(pwm) * maximo / 100.0f));
}

void servo(int us) {
  // Ancho de pulso → ciclo de trabajo de 16 bits en un periodo de 20 000 µs.
  const uint32_t ciclo = us > 0 ? uint32_t(us) * (1UL << SERVO_PWM_BITS) / 20000UL : 0;
  ledcWrite(CANAL_SERVO, ciclo);
}

int pot_mV() {
  uint32_t suma = 0;
  for (int i = 0; i < 4; i++) suma += analogReadMilliVolts(PIN_POT);
  return suma / 4;
}

bool home() { return digitalRead(PIN_HOME) == LOW; }

}  // namespace hw
