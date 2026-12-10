// config.h: pines, frecuencias y límites fijos del firmware.
// Lo que conviene ajustar sin recompilar está en parametros.cpp.
#pragma once
#include <stdint.h>

#define FIRMWARE_ID "BRAZO_2GDL 0.1.0"

// --- Base: motor DC con L298N (canal A) y encoder de cuadratura en el motor ---
constexpr uint8_t PIN_ENA = 14;     // L298N ENA: PWM (magnitud)
constexpr uint8_t PIN_IN1 = 32;     // L298N IN1 \ sentido de giro
constexpr uint8_t PIN_IN2 = 33;     // L298N IN2 /
constexpr uint8_t PIN_ENC_A = 19;
constexpr uint8_t PIN_ENC_B = 21;
constexpr uint8_t PIN_HOME = 27;    // sensor de home: LOW = pestaña detectada

// --- Codo: servo de modelismo con el potenciómetro interno intervenido ---
constexpr uint8_t PIN_SERVO = 18;
constexpr uint8_t PIN_POT = 34;     // ADC1; un divisor 1:2 reduce a la mitad el voltaje del pot

// --- PWM (periférico LEDC) ---
constexpr uint8_t CANAL_MOTOR = 0;
constexpr uint32_t MOTOR_PWM_HZ = 5000;
constexpr uint8_t MOTOR_PWM_BITS = 10;
constexpr uint8_t CANAL_SERVO = 8;
constexpr uint32_t SERVO_PWM_HZ = 50;      // periodo de 20 ms
constexpr uint8_t SERVO_PWM_BITS = 16;

// --- Tarea de control ---
constexpr uint32_t PERIODO_CONTROL_MS = 2;  // 500 Hz
constexpr uint32_t DIVISOR_POT = 10;        // el potenciómetro se lee a 50 Hz
constexpr float FILTRO_POT = 0.2;           // filtro de primer orden del pot (τ ≈ 0.1 s)
constexpr int VENTANA_VELOCIDAD = 10;       // la velocidad se estima en 20 ms
constexpr int MUESTRAS_ENSAYO = 1000;       // ensayo EXP: hasta 2 s a 500 Hz
constexpr uint32_t ENSAYO_MS = 1000;        // duración de EXP si no se indica

// --- Seguridad ---
constexpr uint32_t ORDEN_PWM_MS = 300;        // duración de PWM si no se indica
constexpr uint32_t ORDEN_SERVO_MS = 600;      // duración de SERVO si no se indica
constexpr uint32_t ORDEN_MAX_MS = 2000;       // duración máxima de una orden manual
constexpr uint32_t PAUSA_INVERSION_MS = 300;  // reposo antes de invertir el giro
constexpr float ATASCO_PWM = 40;              // [%] a partir de este PWM se vigila el atasco
constexpr uint32_t ATASCO_MS = 500;           // tanto tiempo sin cuentas = atasco
constexpr int32_t CUENTAS_MAX = 30000;        // el contador PCNT es de 16 bits
constexpr uint32_t HOME_MAX_MS = 15000;       // tiempo máximo de cada etapa del home
constexpr float MARGEN_LIMITE = 5;            // [°] en lazo cerrado, pasar el límite = falla
// Sentido: el motor se aleja de la referencia (signo del encoder o del motor al revés).
constexpr float ALEJAMIENTO_GRADOS = 10;      // error mínimo para vigilarlo
constexpr float ALEJAMIENTO_RAD_S = 0.5;      // velocidad mínima alejándose
constexpr uint32_t ALEJAMIENTO_MS = 250;      // tiempo alejándose = falla
