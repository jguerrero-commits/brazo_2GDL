# Plan del proyecto

## Arquitectura

- **El ESP32 hace el control.** Trayectorias, cinemática, lazos de control y
  seguridad corren en una tarea de tiempo real a 500 Hz. La PC solo manda
  órdenes de alto nivel y recibe telemetría, así que los retrasos del USB no
  afectan al control.
- **Interfaz en Python por USB.** Protocolo de texto simple
  ([protocolo.md](protocolo.md)), fácil de probar desde un monitor serie.
- **Seguridad en el firmware.** Las órdenes manuales caducan solas, hay límites
  por software, detección de atasco y estado de falla.

## Control

**PID por articulación más prealimentación basada en el modelo.** La dinámica
inversa entra al final, como prealimentación calculada sobre la trayectoria
deseada y no como par calculado con la medición.

- **Codo:** es un servo de modelismo con su propio lazo de posición; solo
  acepta un ángulo, no un par. Recibe la trayectoria suavizada y el
  potenciómetro mide el error real.
- **Base:** con reductor, la fricción y la inercia del motor suelen pesar más
  que el acoplamiento entre eslabones. El orden de importancia esperado es:
  fricción de Coulomb, fuerza contraelectromotriz, inercia (incluida su
  variación con q2) y, al final, Coriolis y centrífugos. Se confirma con el
  modelo identificado en Simulink.
- **Velocidad:** la prealimentación usa q̇ y q̈ de la referencia, que son
  limpias. La velocidad medida con el encoder es ruidosa y solo entra en la
  parte derivativa, filtrada.
- **Driver:** el L298N entrega voltaje, no corriente. El par se obtiene con
  el modelo del motor: v = R·i + K_b·ω.

Ley prevista para la base:

```
v = PID(q_d − q) + k_v·q̇_d + k_a·q̈_d + v_c·sign(q̇_d)
```

El firmware tendrá modos seleccionables (P, PD, PID, PID+FF, PID+FF dinámico)
para comparar el error de seguimiento en clase.

## Fases

Cada fase es un pull request.

1. **Firmware base:** estructura, hardware, seguridad, protocolo y parámetros.
2. **Interfaz en Python:** conexión USB, mando manual, estado y gráficas en vivo.
3. **Control en lazo cerrado:** home automático, PID de la base y calibración
   del servo con el potenciómetro.
4. **Trayectorias y cinemática:** perfil trapezoidal, movimiento articular y
   recta en XY (órdenes tipo G0 y G1).
5. **Identificación y prealimentación:** ensayos del motor, modelo
   identificado, modos de control seleccionables y comparación con una
   simulación en MATLAB.
