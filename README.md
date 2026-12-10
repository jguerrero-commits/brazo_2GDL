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
docs/       plan del proyecto y protocolo serie
legado/     firmware e interfaz anteriores (protocolo BRAZO_MANUAL_V2), como referencia
```

- [docs/plan.md](docs/plan.md): arquitectura, estrategia de control y fases.
- [docs/protocolo.md](docs/protocolo.md): órdenes, telemetría, eventos y parámetros.

## Compilar y cargar el firmware

En PowerShell, desde la carpeta del repositorio:

```powershell
python -m venv .venv
.venv\Scripts\activate
pip install -r requirements.txt

cd firmware
pio run                  # compila (la primera vez descarga la plataforma del ESP32)
pio run -t upload        # carga al ESP32 por USB
pio device monitor       # terminal serie: escribe una orden y pulsa Enter
```

## Prueba rápida

Con el monitor serie abierto:

```
ID                 → ID BRAZO_2GDL 0.1.0
ESTADO             → T,ms,cuentas,q1,pot_mV,home,cero,pwm,servo_us,modo
PWM 40 500         → la base gira 0.5 s; las cuentas deben aumentar
SERVO 1500 1000    → el servo va al centro durante 1 s
PAR                → lista los parámetros
PARO               → apaga todo
```

## Estado

- [x] Fase 1: firmware base (hardware, seguridad, protocolo, parámetros)
- [ ] Fase 2: interfaz en Python por USB
- [ ] Fase 3: control de la base y calibración del servo
- [ ] Fase 4: trayectorias y cinemática
- [ ] Fase 5: prealimentación dinámica
