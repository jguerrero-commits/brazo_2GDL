// protocolo.h: órdenes por el puerto serie (USB). Ver docs/protocolo.md.
#pragma once

// Lee las órdenes recibidas y envía respuestas, eventos y telemetría.
// Se llama continuamente desde loop().
void protocolo_atender();
