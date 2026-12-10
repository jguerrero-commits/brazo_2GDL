#include <Arduino.h>
#include <stdlib.h>
#include <string.h>

// ESP32 clásico, Arduino-ESP32 2.0.17 (PlatformIO espressif32 6.13.0).
const uint8_t PIN_A = 19, PIN_B = 21, PIN_HOME = 27, PIN_POT = 34;
const uint8_t PIN_ENA = 14, PIN_IN1 = 32, PIN_IN2 = 33, PIN_SERVO = 18;
const uint8_t CANAL_MOTOR = 0, CANAL_SERVO = 8;
const int PWM_MAXIMO = 100;
// Ventana inicial de mando; NO equivale a un rango angular calibrado.
const int SERVO_MIN_US = 1000, SERVO_MAX_US = 2000;
const uint32_t LIMITE_MOTOR_MS = 300, LIMITE_SERVO_MS = 600;

volatile int32_t cuentas = 0;
volatile uint8_t estadoAnterior = 0;
portMUX_TYPE bloqueo = portMUX_INITIALIZER_UNLOCKED;
bool motorListo = false, servoListo = false, servoActivo = false;
int movimientoActual = 0, pulsoServo = 1500;
uint32_t ultimaOrdenMotor = 0, ultimaOrdenServo = 0;
int ultimoSentidoMotor = 0;
uint32_t ultimoParoMotor = 0;

void IRAM_ATTR leerEncoder() {
  portENTER_CRITICAL_ISR(&bloqueo);
  uint8_t actual = (digitalRead(PIN_A) << 1) | digitalRead(PIN_B);
  switch ((estadoAnterior << 2) | actual) {
    case 0b0001: case 0b0111: case 0b1110: case 0b1000: cuentas++; break;
    case 0b0010: case 0b1011: case 0b1101: case 0b0100: cuentas--; break;
    default: break;
  }
  estadoAnterior = actual;
  portEXIT_CRITICAL_ISR(&bloqueo);
}

void detenerMotor() {
  if (motorListo) ledcWrite(CANAL_MOTOR, 0);
  digitalWrite(PIN_IN1, LOW);
  digitalWrite(PIN_IN2, LOW);
  if (movimientoActual != 0) ultimoParoMotor = millis();
  movimientoActual = 0;
}

void apagarServo() {
  if (servoListo) ledcWrite(CANAL_SERVO, 0);
  servoActivo = false;
}

void detenerTodo() {
  detenerMotor();
  apagarServo();
}

void moverMotor(int porcentaje) {
  if (porcentaje == 0) {
    detenerMotor();
    Serial.println("MOTOR: detenido");
    return;
  }
  if (!motorListo) {
    Serial.println("ERROR: PWM del motor no disponible");
    return;
  }
  int sentido = porcentaje > 0 ? 1 : -1;
  if (movimientoActual != 0 && sentido != ultimoSentidoMotor) {
    detenerMotor();
    Serial.println("MOTOR: detenido antes de invertir");
    return;
  }
  if (movimientoActual == 0 && ultimoSentidoMotor != 0 &&
      sentido != ultimoSentidoMotor && millis() - ultimoParoMotor < 300) {
    Serial.println("MOTOR: espera antes de invertir");
    return;
  }
  if (movimientoActual == 0) {
    ledcWrite(CANAL_MOTOR, 0);
    // Sentido comprobado: orden positiva aumenta cuentas.
    digitalWrite(PIN_IN1, porcentaje > 0 ? LOW : HIGH);
    digitalWrite(PIN_IN2, porcentaje > 0 ? HIGH : LOW);
  }
  ledcWrite(CANAL_MOTOR, (abs(porcentaje) * 255) / 100);
  if (movimientoActual != porcentaje) {
    Serial.print("MOTOR: PWM "); Serial.print(porcentaje); Serial.println("%");
  }
  movimientoActual = porcentaje;
  ultimoSentidoMotor = sentido;
  ultimaOrdenMotor = millis();
}

void moverServo(int pulso) {
  if (!servoListo) {
    double frecuencia = ledcSetup(CANAL_SERVO, 50, 16);
    if (frecuencia <= 0) {
      Serial.println("ERROR: PWM del servo no disponible");
      return;
    }
    ledcWrite(CANAL_SERVO, 0);
    ledcAttachPin(PIN_SERVO, CANAL_SERVO);
    servoListo = true;
  }
  pulsoServo = pulso;
  ledcWrite(CANAL_SERVO, (uint32_t(pulso) * 65536UL) / 20000UL);
  servoActivo = true;
  ultimaOrdenServo = millis();
  Serial.print("SERVO: manteniendo "); Serial.print(pulso); Serial.println(" us");
}

bool leerEntero(const char* texto, long minimo, long maximo, long& valor) {
  char* fin;
  valor = strtol(texto, &fin, 10);
  return fin != texto && *fin == '\0' && valor >= minimo && valor <= maximo;
}

void informarHome() {
  Serial.println(digitalRead(PIN_HOME) == LOW ?
      "HOME: pestana detectada" : "HOME: fuera de referencia");
}

void procesarOrden(const char* orden) {
  long valor;
  if (strcmp(orden, "HELLO") == 0) {
    Serial.println("BRAZO_MANUAL_V2");
    informarHome();
  } else if (strcmp(orden, "STOP") == 0) {
    detenerTodo();
    Serial.println("MOTOR: detenido");
    Serial.println("SERVO: pulsos desactivados");
  } else if (strcmp(orden, "SERVO_OFF") == 0) {
    apagarServo();
    Serial.println("SERVO: pulsos desactivados");
  } else if (strcmp(orden, "SERVO_KEEP") == 0) {
    // Un mantenimiento tardío nunca reactiva por sí mismo el servo.
    if (servoActivo) ultimaOrdenServo = millis();
  } else if (strcmp(orden, "SERVO_CENTRO") == 0) {
    moverServo(1500);
  } else if (strcmp(orden, "SERVO_1450") == 0) {
    moverServo(1450);
  } else if (strcmp(orden, "SERVO_1550") == 0) {
    moverServo(1550);
  } else if (strncmp(orden, "S,", 2) == 0 &&
             leerEntero(orden + 2, SERVO_MIN_US, SERVO_MAX_US, valor)) {
    moverServo((int)valor);
  } else if (strncmp(orden, "M,", 2) == 0 &&
             leerEntero(orden + 2, -PWM_MAXIMO, PWM_MAXIMO, valor)) {
    moverMotor((int)valor);
  } else if (strcmp(orden, "ZERO_HOME") == 0) {
    if (movimientoActual == 0 && digitalRead(PIN_HOME) == LOW) {
      portENTER_CRITICAL(&bloqueo);
      cuentas = 0;
      portEXIT_CRITICAL(&bloqueo);
      Serial.println("BASE: cero establecido en home");
    } else {
      Serial.println("BASE: para fijar cero, detente con la pestana detectada");
    }
  } else {
    detenerTodo();
    Serial.println("ERROR: orden invalida; salidas desactivadas");
  }
}

void recibirOrdenes() {
  static char linea[40];
  static size_t longitud = 0;
  static bool descartar = false;
  uint8_t procesados = 0;
  while (Serial.available() && procesados++ < 64) {
    char c = (char)Serial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      if (!descartar && longitud) {
        linea[longitud] = '\0'; procesarOrden(linea);
      }
      longitud = 0; descartar = false;
    } else if (!descartar) {
      if (longitud < sizeof(linea) - 1) linea[longitud++] = c;
      else {
        descartar = true; longitud = 0; detenerTodo();
        Serial.println("ERROR: orden demasiado larga");
      }
    }
  }
}

void vigilarComunicacion() {
  uint32_t ahora = millis();
  if (movimientoActual && ahora - ultimaOrdenMotor >= LIMITE_MOTOR_MS) {
    detenerMotor(); Serial.println("MOTOR: detenido por tiempo");
  }
  if (servoActivo && ahora - ultimaOrdenServo >= LIMITE_SERVO_MS) {
    apagarServo(); Serial.println("SERVO: detenido por tiempo");
  }
}

void setup() {
  pinMode(PIN_ENA, OUTPUT); pinMode(PIN_IN1, OUTPUT);
  pinMode(PIN_IN2, OUTPUT); pinMode(PIN_SERVO, OUTPUT);
  digitalWrite(PIN_ENA, LOW); digitalWrite(PIN_IN1, LOW);
  digitalWrite(PIN_IN2, LOW); digitalWrite(PIN_SERVO, LOW);
  Serial.begin(115200);
  motorListo = ledcSetup(CANAL_MOTOR, 5000, 8) > 0;
  if (motorListo) ledcAttachPin(PIN_ENA, CANAL_MOTOR);
  detenerTodo();
  pinMode(PIN_HOME, INPUT); pinMode(PIN_A, INPUT); pinMode(PIN_B, INPUT);
  pinMode(PIN_POT, INPUT);
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_POT, ADC_11db);
  estadoAnterior = (digitalRead(PIN_A) << 1) | digitalRead(PIN_B);
  attachInterrupt(digitalPinToInterrupt(PIN_A), leerEncoder, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_B), leerEncoder, CHANGE);
  Serial.println("BRAZO_MANUAL_V2");
  if (!motorListo) Serial.println("ERROR: PWM del motor no disponible");
}

void loop() {
  vigilarComunicacion();
  recibirOrdenes();
  vigilarComunicacion();
  static int homeAnterior = -1;
  int home = digitalRead(PIN_HOME);
  if (home != homeAnterior) { homeAnterior = home; informarHome(); }
  static uint32_t anterior = 0;
  uint32_t ahora = millis();
  if (ahora - anterior >= 100) {
    anterior = ahora;
    portENTER_CRITICAL(&bloqueo);
    int32_t copia = cuentas;
    portEXIT_CRITICAL(&bloqueo);
    Serial.print("ENC,"); Serial.print(ahora); Serial.print(','); Serial.println(copia);
    uint32_t suma = 0;
    for (uint8_t i = 0; i < 8; i++) suma += analogReadMilliVolts(PIN_POT);
    Serial.print("POT,"); Serial.println(suma / 8);
  }
}
