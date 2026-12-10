#include "protocolo.h"

#include <Arduino.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "config.h"
#include "control.h"
#include "parametros.h"

namespace {

uint32_t periodoTelemetria = 0;  // [ms]; 0 = telemetría apagada

bool aEntero(const char* s, long minimo, long maximo, long& v) {
  if (!s) return false;
  char* fin;
  v = strtol(s, &fin, 10);
  return fin != s && *fin == '\0' && v >= minimo && v <= maximo;
}

bool aReal(const char* s, float& v) {
  if (!s) return false;
  char* fin;
  v = strtof(s, &fin);
  return fin != s && *fin == '\0' && isfinite(v);
}

// Duración opcional de PWM y SERVO.
bool aDuracion(const char* s, uint32_t defecto, uint32_t& ms) {
  long v = defecto;
  if (s && !aEntero(s, 1, ORDEN_MAX_MS, v)) return false;
  ms = v;
  return true;
}

void responder(const char* orden, const char* error) {
  if (error) Serial.printf("ERROR %s: %s\n", orden, error);
  else Serial.printf("OK %s\n", orden);
}

// Nombres de las columnas de la línea T, en el mismo orden que enviarEstado().
const char* const CAMPOS =
    "CAMPOS ms,cuentas,q1,q1_ref,w1,q2,q2_ref,pot_mV,home,cero,pwm,servo_us,modo";

void enviarEstado() {
  const Estado e = control_estado();
  Serial.printf("T,%lu,%ld,%.2f,%.2f,%.1f,%.1f,%.1f,%d,%d,%d,%.1f,%d,%s\n", (unsigned long)e.ms,
                (long)e.cuentas, e.q1, e.q1_ref, e.w1, e.q2, e.q2_ref, e.pot_mV, e.home, e.cero,
                e.pwm, e.servo_us, texto(e.modo));
}

// Ejecuta una orden con hasta dos argumentos. false = orden no válida.
bool ejecutar(const char* orden, const char* a1, const char* a2) {
  long n;
  float x, y = NAN;
  uint32_t ms;
  if (!strcmp(orden, "ID") && !a1) {
    Serial.println("ID " FIRMWARE_ID);
  } else if (!strcmp(orden, "CAMPOS") && !a1) {
    Serial.println(CAMPOS);
  } else if (!strcmp(orden, "ESTADO") && !a1) {
    enviarEstado();
  } else if (!strcmp(orden, "TEL") && !a2 && aEntero(a1, 0, 50, n)) {
    periodoTelemetria = n ? 1000 / n : 0;
    responder(orden, nullptr);
  } else if (!strcmp(orden, "PWM") && aReal(a1, x) && aDuracion(a2, ORDEN_PWM_MS, ms)) {
    responder(orden, control_pwm(x, ms));
  } else if (!strcmp(orden, "SERVO") && aEntero(a1, 0, 2000, n) &&
             aDuracion(a2, ORDEN_SERVO_MS, ms)) {
    responder(orden, control_servo(n, ms));
  } else if (!strcmp(orden, "CERO") && !a1) {
    responder(orden, control_cero());
  } else if (!strcmp(orden, "G28") && !a1) {
    responder(orden, control_home());
  } else if (!strcmp(orden, "POS") && aReal(a1, x) && (!a2 || aReal(a2, y))) {
    responder(orden, control_posicion(x, y));  // sin q2, el codo no cambia
  } else if (!strcmp(orden, "CAL") && a1 && (!strcasecmp(a1, "A") || !strcasecmp(a1, "B")) &&
             aReal(a2, x)) {
    responder(orden, control_calibrar(toupper(a1[0]), x));
  } else if (!strcmp(orden, "PARO") && !a1) {
    control_paro();
    responder(orden, nullptr);
  } else if (!strcmp(orden, "PAR") && !a1) {
    parametros_listar(Serial);
    responder(orden, nullptr);
  } else if (!strcmp(orden, "PAR") && aReal(a2, x)) {
    responder(orden, parametros_fijar(a1, x, control_en_movimiento()));
  } else if (!strcmp(orden, "GUARDAR") && !a1) {
    responder(orden, parametros_guardar() ? nullptr : "no se pudo escribir la flash");
  } else {
    return false;
  }
  return true;
}

void procesar(char* linea) {
  char* orden = strtok(linea, " ");
  if (!orden) return;
  const char* a1 = strtok(nullptr, " ");
  const char* a2 = strtok(nullptr, " ");
  const bool sobran = strtok(nullptr, " ") != nullptr;
  for (char* c = orden; *c; c++) *c = toupper(*c);

  if (sobran || !ejecutar(orden, a1, a2)) {
    // Orden desconocida o mal escrita: por seguridad se apaga todo.
    control_paro();
    Serial.printf("ERROR orden no valida: %s (salidas apagadas)\n", orden);
  }
}

void leerOrdenes() {
  static char linea[64];
  static size_t largo = 0;
  static bool descartar = false;
  while (Serial.available()) {
    const char c = Serial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      if (!descartar && largo) {
        linea[largo] = '\0';
        procesar(linea);
      }
      largo = 0;
      descartar = false;
    } else if (descartar) {
      continue;
    } else if (largo < sizeof(linea) - 1) {
      linea[largo++] = c;
    } else {
      descartar = true;
      control_paro();
      Serial.println("ERROR orden demasiado larga (salidas apagadas)");
    }
  }
}

}  // namespace

void protocolo_atender() {
  leerOrdenes();

  Evento e;
  while (control_evento(e)) Serial.printf("EVENTO %s\n", texto(e));

  static uint32_t ultimo = 0;
  const uint32_t ahora = millis();
  if (periodoTelemetria && ahora - ultimo >= periodoTelemetria) {
    ultimo = ahora;
    enviarEstado();
  }
}
