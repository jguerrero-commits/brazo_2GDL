# brazo_2GDL

Brazo SCARA educativo de 2 grados de libertad controlado con un ESP32.
Proyecto desarrollado para aprendizaje de control de movimiento.

| Articulación | Actuador | Sensor |
|---|---|---|
| Base (q1) | motor DC con reductor, driver L298N | encoder de cuadratura en el motor, sensor de home |
| Codo (q2) | servo de modelismo | potenciómetro interno del servo |

## Estructura

```
firmware/   firmware del ESP32 (PlatformIO, Arduino-ESP32 2.0.17)
  src/          tarea de control, hardware, protocolo y parámetros
  lib/calculo/  cálculos sin dependencias de Arduino, probados en la PC
interfaz/   interfaz en Python (PySide6) por USB
simulacion/ simulación en MATLAB de la base con el modelo identificado
docs/       plan del proyecto y protocolo serie
legado/     firmware e interfaz anteriores (protocolo BRAZO_MANUAL_V2), como referencia
```

- [docs/plan.md](docs/plan.md): arquitectura, estrategia de control y fases.
- [docs/protocolo.md](docs/protocolo.md): órdenes, telemetría, eventos y parámetros.
- [docs/pruebas.md](docs/pruebas.md): guía para probar todo en el brazo, paso a paso.

## Instalación

En PowerShell, desde la carpeta del repositorio:

```powershell
python -m venv .venv
.venv\Scripts\activate
pip install -r requirements.txt
```

## Interfaz

```powershell
python -m interfaz
```

Elige el puerto del ESP32 y pulsa Conectar. Los botones de movimiento se
mantienen pulsados; al soltarlos, al cambiar de pestaña o si la ventana pierde
el foco, el brazo se detiene. `Esc` o el botón PARO apagan todo. La consola de
abajo envía cualquier orden del [protocolo](docs/protocolo.md).

Pestañas: Manual, Control (home, posición, PID, prealimentación y error de
cada movimiento), Movimiento (código G y programas), Calibración del codo,
Identificación del motor y Parámetros. A la derecha, gráficas en tiempo real
y la vista superior del brazo.

## Simulación

Graba un movimiento con "Grabar CSV" (se guarda también un JSON con los
parámetros) y compáralo con el modelo identificado en MATLAB:

```matlab
cd simulacion
simular_base('ruta\telemetria.csv')
```

## Firmware

```powershell
cd firmware
pio run                  # compila (la primera vez descarga la plataforma del ESP32)
pio run -t upload        # carga al ESP32 por USB
pio device monitor       # terminal serie: escribe una orden y pulsa Enter
```

## Pruebas

```powershell
python -m pytest interfaz        # interfaz
cd firmware
pio test -e pruebas              # cálculos del firmware (lib/calculo), en la PC
```

En Linux o macOS, cambiar `platform = windows_x86` por `platform = native` en
el entorno `pruebas` de `firmware/platformio.ini`.

## Prueba rápida del firmware

Con el monitor serie abierto:

```
ID                 → ID BRAZO_2GDL 0.1.0
CAMPOS             → nombres de las columnas de la telemetría
ESTADO             → una línea T con el estado actual
PWM 40 500         → la base gira 0.5 s; las cuentas deben aumentar
SERVO 1500 1000    → el servo va al centro durante 1 s
PAR                → lista los parámetros
PARO               → apaga todo
```

## Estado

- [x] Fase 1: firmware base (hardware, seguridad, protocolo, parámetros)
- [x] Fase 2: interfaz en Python por USB
- [x] Fase 3: lazo cerrado (home, PID de la base, calibración del servo)
- [x] Fase 4: trayectorias y cinemática (G0, G1, programas)
- [x] Fase 5: identificación del motor, prealimentación y simulación
