// Firmware del brazo de 2 GDL (ESP32). Órdenes por USB: ver docs/protocolo.md.
#include <Arduino.h>

#include "config.h"
#include "control.h"
#include "hardware.h"
#include "parametros.h"
#include "protocolo.h"

void setup() {
  Serial.begin(115200);
  if (!hw::iniciar()) {
    // Sin PWM no hay forma segura de mandar los actuadores: las salidas quedan en bajo.
    for (;;) {
      Serial.println("ERROR no se pudo configurar el PWM");
      delay(1000);
    }
  }
  parametros_cargar();
  control_iniciar();
  Serial.println("ID " FIRMWARE_ID);
}

void loop() {
  protocolo_atender();
  delay(1);
}
