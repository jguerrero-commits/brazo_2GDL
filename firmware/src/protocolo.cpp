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
    "CAMPOS ms,cuentas,q1,q1_ref,w1,q2,q2_ref,pot_mV,home,cero,pwm,pwm_ff,servo_us,mov,modo";

void enviarEstado() {
  const Estado e = control_estado();
  Serial.printf("T,%lu,%ld,%.2f,%.2f,%.1f,%.1f,%.1f,%d,%d,%d,%.1f,%.1f,%d,%d,%s\n",
                (unsigned long)e.ms, (long)e.cuentas, e.q1, e.q1_ref, e.w1, e.q2, e.q2_ref,
                e.pot_mV, e.home, e.cero, e.pwm, e.pwm_ff, e.servo_us, e.mov, texto(e.modo));
}

// Al terminar un ensayo EXP: una línea D,t_ms,cuentas por muestra y FIN EXP n.
void enviarEnsayo() {
  const int32_t* cuentas;
  int n;
  if (!control_ensayo_terminado(cuentas, n)) return;
  for (int k = 0; k < n; k++) {
    Serial.printf("D,%lu,%ld\n", (unsigned long)(k * PERIODO_CONTROL_MS), (long)cuentas[k]);
  }
  Serial.printf("FIN EXP %d\n", n);
}

// --- Código G ---

float avance = NAN;  // F de G1, se conserva entre órdenes [mm/min]; NAN = f_defecto

// Palabras de una línea de código G, como X120 o F1500.
struct Palabras {
  float valor[26];
  bool hay[26] = {};
  bool tiene(char letra) const { return hay[letra - 'A']; }
  float operator[](char letra) const { return tiene(letra) ? valor[letra - 'A'] : NAN; }
};

// false si alguna palabra no está en 'permitidas', está repetida o mal escrita.
bool leerPalabras(const char* const* args, int n, const char* permitidas, Palabras& p) {
  for (int i = 0; i < n; i++) {
    const char letra = toupper(args[i][0]);
    if (letra < 'A' || letra > 'Z' || !strchr(permitidas, letra) || p.tiene(letra)) return false;
    if (!aReal(args[i] + 1, p.valor[letra - 'A'])) return false;
    p.hay[letra - 'A'] = true;
  }
  return true;
}

// G28: home. G0 A B: articular [°]. G0 X Y: a un punto con interpolación
// articular. G1 X Y F: recta [mm, mm/min]. Un eje omitido conserva su valor.
bool ejecutarG(const char* orden, const char* const* args, int n) {
  long g;
  Palabras p;
  if (!aEntero(orden + 1, 0, 99, g)) return false;
  if (g == 28 && n == 0) {
    responder(orden, control_home());
  } else if (g == 0 && n > 0 && leerPalabras(args, n, "ABXY", p)) {
    const bool articular = p.tiene('A') || p.tiene('B');
    if (articular && (p.tiene('X') || p.tiene('Y'))) responder(orden, "no mezcles A B con X Y");
    else if (articular) responder(orden, control_mover_articular(p['A'], p['B']));
    else responder(orden, control_mover_xy(p['X'], p['Y'], NAN, false));
  } else if (g == 1 && n > 0 && leerPalabras(args, n, "XYF", p)) {
    if (p.tiene('F') && !(p['F'] > 0)) {
      responder(orden, "F debe ser positiva");
      return true;
    }
    if (p.tiene('F')) avance = p['F'];
    if (!p.tiene('X') && !p.tiene('Y')) responder(orden, nullptr);  // solo cambia F
    else responder(orden, control_mover_xy(p['X'], p['Y'], isnan(avance) ? par.f_defecto : avance, true));
  } else {
    return false;
  }
  return true;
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
  } else if (!strcmp(orden, "EXP") && aReal(a1, x) && aDuracion(a2, ENSAYO_MS, ms)) {
    responder(orden, control_ensayo(x, ms));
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
  constexpr int MAX_ARGUMENTOS = 4;  // G1 X Y F
  char* orden = strtok(linea, " ");
  if (!orden) return;
  const char* args[MAX_ARGUMENTOS + 1] = {};
  int n = 0;
  while (n <= MAX_ARGUMENTOS && (args[n] = strtok(nullptr, " ")) != nullptr) n++;
  for (char* c = orden; *c; c++) *c = toupper(*c);

  // Código G: una G seguida de un número (GUARDAR no lo es).
  const bool codigoG = orden[0] == 'G' && isdigit(orden[1]);
  bool valida = false;
  if (codigoG && n <= MAX_ARGUMENTOS) valida = ejecutarG(orden, args, n);
  else if (!codigoG && n <= 2) valida = ejecutar(orden, args[0], args[1]);
  if (!valida) {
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
  enviarEnsayo();

  static uint32_t ultimo = 0;
  const uint32_t ahora = millis();
  if (periodoTelemetria && ahora - ultimo >= periodoTelemetria) {
    ultimo = ahora;
    enviarEstado();
  }
}
