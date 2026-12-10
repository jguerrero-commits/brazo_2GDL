# Protocolo serie

USB a 115200 baud. Cada orden es una línea de texto terminada en `\n` (el `\r`
se ignora). Las órdenes no distinguen mayúsculas; los mensajes del ESP32 son
ASCII, sin acentos.

## Órdenes

### Información

| Orden | Efecto | Respuesta |
|---|---|---|
| `ID` | identifica el firmware | `ID BRAZO_2GDL 0.1.0` |
| `CAMPOS` | nombres de las columnas de la telemetría | `CAMPOS ms,cuentas,...` |
| `ESTADO` | una muestra del estado | línea `T,...` |
| `TEL <hz>` | telemetría periódica, 0 a 50 Hz (0 = apagada; al arrancar está apagada) | `OK TEL` |

### Mando manual (modos `APAGADO` y `MANUAL`)

| Orden | Efecto | Respuesta |
|---|---|---|
| `PWM <pct> [ms]` | base en lazo abierto, −100 a 100 %, durante `ms` (300 por defecto, máximo 2000); `PWM 0` la detiene | `OK PWM` |
| `SERVO <us> [ms]` | pulso al servo dentro de `servo_min..servo_max`, durante `ms` (600 por defecto, máximo 2000); `SERVO 0` quita los pulsos | `OK SERVO` |
| `CERO` | fija el cero del encoder; solo con la base detenida sobre el home | `OK CERO` |
| `CAL A <q2>` / `CAL B <q2>` | con el servo sostenido por `SERVO`, guarda un punto de calibración: el ángulo medido `q2` [°], el pulso y el potenciómetro | `OK CAL` |

### Lazo cerrado

| Orden | Efecto | Respuesta |
|---|---|---|
| `G28` | home automático: busca la pestaña en `home_sentido` y fija el cero (modo `HOME`); al terminar envía `EVENTO HOME_OK` | `OK G28` |
| `POS <q1> [q2]` | escalón de referencia en grados (modo `POSICION`), útil para ajustar el PID; sin `q2` el codo no cambia. Requiere el cero; `q2` requiere el servo calibrado | `OK POS` |

### Trayectorias (código G)

| Orden | Efecto | Respuesta |
|---|---|---|
| `G0 A<q1> B<q2>` | movimiento articular [°]: las dos articulaciones empiezan y terminan juntas, con perfil trapezoidal y sin pasar `v1_max`, `a1_max`, `v2_max`, `a2_max` | `OK G0` |
| `G0 X<x> Y<y>` | a un punto [mm] con interpolación articular (camino curvo en XY) | `OK G0` |
| `G1 X<x> Y<y> [F<f>]` | recta en XY [mm] con rapidez máxima `F` [mm/min] y aceleración `a_xy`; `F` se conserva para los siguientes `G1` (al arrancar vale `f_defecto`). `G1 F<f>` solo cambia la rapidez | `OK G1` |

Un eje omitido conserva su valor actual. Al terminar el movimiento llega
`EVENTO FIN_MOV`; mientras dura, otro `G0`, `G1` o `POS` se rechaza. Antes de
aceptar una orden, el firmware revisa 50 puntos de la trayectoria: alcance,
límites de q1, alcance del servo y velocidad articular (cerca de una
singularidad, una recta exige velocidades articulares muy grandes y se
rechaza). `G1` exige que el codo ya esté en la rama del parámetro `codo`.

### Identificación

| Orden | Efecto | Respuesta |
|---|---|---|
| `EXP <pwm> [ms]` | ensayo de identificación (modo `ENSAYO`): escalón de PWM a la base desde el reposo, durante `ms` (1000 por defecto, máximo 2000), registrando el encoder a 500 Hz. Requiere el cero; se detiene antes si llega a un límite | `OK EXP`, y al terminar una línea `D,<t_ms>,<cuentas>` por muestra y `FIN EXP <n>` |

### Generales

| Orden | Efecto | Respuesta |
|---|---|---|
| `PARO` | apaga motor y servo, vuelve a manual y borra la falla | `OK PARO` |
| `PAR` | lista los parámetros | líneas `PAR`, luego `OK PAR` |
| `PAR <nombre> <valor>` | cambia un parámetro; con el brazo en movimiento solo las ganancias | `OK PAR` |
| `GUARDAR` | guarda los parámetros en la flash | `OK GUARDAR` |

Si una orden se rechaza, la respuesta es `ERROR <orden>: <motivo>` y el estado
no cambia, salvo un `PWM` en sentido contrario al giro actual, que detiene la
base (`motor detenido antes de invertir`). `PWM 0` y `SERVO 0` siempre se
aceptan. Una orden desconocida o mal escrita apaga todas las salidas:
`ERROR orden no valida: <orden> (salidas apagadas)`.

Para mantener un movimiento manual, la interfaz repite la orden antes de que
caduque (por ejemplo, `PWM 40` cada 100 ms). Si la comunicación se corta, el
brazo se detiene solo. En `POSICION` el brazo sostiene la referencia hasta
recibir `PARO`.

## Telemetría

```
T,ms,cuentas,q1,q1_ref,w1,q2,q2_ref,pot_mV,home,cero,pwm,pwm_ff,servo_us,mov,modo
```

`CAMPOS` devuelve los nombres en el mismo orden. Conviene leer las columnas
por nombre: las fases siguientes agregan campos. Un valor que no existe se
envía como `nan`.

| Campo | Significado |
|---|---|
| `ms` | instante de la muestra [ms] |
| `cuentas` | encoder de la base |
| `q1` | ángulo de la base respecto al cero [°] |
| `q1_ref` | referencia de la base [°]; `nan` fuera de `POSICION` |
| `w1` | velocidad de la base, estimada en una ventana de 20 ms [°/s] |
| `q2` | ángulo del codo según el potenciómetro [°]; `nan` sin calibrar |
| `q2_ref` | referencia del codo [°]; `nan` si el servo no tiene mando en `POSICION` |
| `pot_mV` | potenciómetro del codo, filtrado, medido en el pin del ADC [mV] |
| `home` | 1 = pestaña de home detectada |
| `cero` | 1 = el cero ya se fijó y los límites de la base están activos |
| `pwm` | PWM aplicado a la base [%] |
| `pwm_ff` | parte del PWM que viene de la prealimentación [%]; 0 fuera de `POSICION` |
| `servo_us` | pulso aplicado al servo [µs]; 0 = sin pulsos |
| `mov` | 1 = hay una trayectoria (`G0` o `G1`) en curso |
| `modo` | `APAGADO`, `MANUAL`, `HOME`, `POSICION`, `ENSAYO` o `FALLA` |

## Eventos

El ESP32 los envía cuando ocurren, como `EVENTO <código> <descripción>`.

| Código | Causa | Efecto |
|---|---|---|
| `TIEMPO_MOTOR` | la orden PWM caducó | motor detenido |
| `TIEMPO_SERVO` | la orden SERVO caducó | servo sin pulsos |
| `LIMITE` | en manual, la base llegó a `q1_min` o `q1_max` | motor detenido |
| `LIMITE` | en `POSICION`, la base pasó un límite por más de 5° | **falla** |
| `ATASCO` | PWM ≥ 40 % (o buscando el home) durante 500 ms sin cambio en el encoder | **falla** |
| `ENCODER` | más de 30 000 cuentas (límite del contador de 16 bits) | **falla** |
| `HOME_OK` | el home terminó y el cero quedó fijado | vuelve a `APAGADO` |
| `HOME_TIEMPO` | una etapa del home tardó más de 15 s | **falla** |
| `SENTIDO` | en `POSICION`, el motor se aleja de la referencia durante 250 ms (error > 10°) | **falla** |
| `FIN_MOV` | terminó la trayectoria; el brazo sostiene el punto final | — |
| `TRAYECTORIA` | la referencia salió del alcance durante el movimiento (no debería ocurrir: se valida antes) | **falla** |

En falla se apagan todas las salidas y se rechazan las órdenes de movimiento
hasta recibir `PARO`.

## Parámetros

| Nombre | Por defecto | Unidad | Uso |
|---|---|---|---|
| `sentido_motor` | 1 | ±1 | −1 invierte el giro del motor de la base |
| `sentido_encoder` | 1 | ±1 | −1 invierte el signo de las cuentas |
| `cuentas_vuelta` | 626 | cuentas | cuentas del encoder por vuelta de la base (313 por 180° medidas) |
| `q1_min`, `q1_max` | −180, 180 | ° | límites de la base, activos después del cero |
| `pwm_max` | 100 | % | PWM máximo de la base, también en lazo cerrado |
| `servo_min`, `servo_max` | 1450, 1550 | µs | pulsos permitidos al servo (intervalo ya probado) |
| `L1`, `L2` | 0.08, 0.08 | m | longitudes de los eslabones |
| `m1`, `m2` | 0.2, 0.2 | kg | masas de los eslabones |
| `kp` | 30 | V/rad | ganancia proporcional (ajustable en movimiento) |
| `ki` | 0 | V/(rad·s) | ganancia integral (ajustable en movimiento) |
| `kd` | 0.5 | V·s/rad | ganancia derivativa (ajustable en movimiento) |
| `v_fuente` | 10 | V | voltaje en el motor con PWM al 100 % (alimentación del L298N menos unos 2 V) |
| `home_sentido` | −1 | ±1 | sentido de giro en que se busca la pestaña |
| `home_pwm` | 35 | % | PWM durante el home |
| `cal_q_a`, `cal_us_a`, `cal_mv_a` | 0, 1500, 0 | °, µs, mV | punto A de la calibración del codo (se llenan con `CAL A`) |
| `cal_q_b`, `cal_us_b`, `cal_mv_b` | 0, 1500, 0 | °, µs, mV | punto B (con `CAL B`) |
| `v1_max`, `a1_max` | 90, 180 | °/s, °/s² | límites de la base en las trayectorias |
| `v2_max`, `a2_max` | 60, 120 | °/s, °/s² | límites del codo en las trayectorias |
| `f_defecto` | 1200 | mm/min | rapidez de `G1` si nunca se indicó `F` |
| `a_xy` | 100 | mm/s² | aceleración sobre la recta de `G1` |
| `codo` | 1 | ±1 | rama de la cinemática inversa: +1 con q2 ≥ 0, −1 con q2 ≤ 0 |
| `ff` | 0 | 0, 1, 2 | prealimentación: 0 solo PID, 1 modelo del motor, 2 dinámica inversa (ajustable en movimiento) |
| `k_v` | 0 | V·s/rad | modelo identificado: voltaje por velocidad |
| `k_a` | 0 | V·s²/rad | modelo identificado: voltaje por aceleración |
| `v_c` | 0 | V | modelo identificado: fricción de Coulomb |
| `c_par` | 0 | V/(N·m) | voltios por N·m en la base, c = R/k_v (modo 2) |
| `J_r` | 0 | kg·m² | inercia del rotor reflejada a la base (modo 2) |

Los cambios con `PAR` o `CAL` se pierden al reiniciar si no se envía `GUARDAR`.

**Sentidos.** Con PWM positivo las cuentas deben crecer. Si decrecen, cambiar
`sentido_encoder` (o `sentido_motor`) a −1. Para que q1 positivo sea el giro
antihorario visto desde arriba, como en la cinemática, se invierten los dos.

**PID.** Trabaja en unidades SI: el error está en radianes y la salida en
voltios, que se convierten a PWM con `v_fuente`. La salida se limita a
`v_fuente · pwm_max / 100`.

**Prealimentación.** Se suma a la salida del PID antes de la saturación y se
calcula con la referencia (q, q̇, q̈ deseados), no con la medición:

- `ff 1`: v_ff = k_v·q̇ + k_a·q̈ + v_c·sign(q̇)
- `ff 2`: v_ff = k_v·q̇ + v_c·sign(q̇) + c·[(J_r + M11)·q̈1 + M12·q̈2 − h·(2·q̇1·q̇2 + q̇2²)],
  con M11, M12 y h del modelo de la práctica 10 (eslabones como barras
  uniformes de masas `m1`, `m2` y longitudes `L1`, `L2`).

Los valores se obtienen en la pestaña Identificación de la interfaz.

## Primera prueba en lazo cerrado

1. Con `PWM 40 500`, comprobar que las cuentas crecen. Si no, corregir los
   sentidos y `GUARDAR`.
2. `G28`. Si la base gira alejándose de la pestaña, `PARO`, cambiar
   `home_sentido` y repetir. Si no se mueve (`ATASCO`), subir `home_pwm`.
3. `POS 10`: escalón pequeño. Si aparece `SENTIDO`, el signo está mal.
4. Ajustar `kp` y `kd` observando la respuesta a escalones; agregar `ki` al
   final para quitar el error en estado estacionario.
5. Calibrar el codo: `SERVO 1460`, medir el ángulo, `CAL A <ángulo>`;
   `SERVO 1540`, medir, `CAL B <ángulo>`; `GUARDAR`. Después, `POS <q1> <q2>`.
6. Revisar `L1` y `L2` y probar `G0 A.. B..`, luego `G0 X.. Y..` y `G1`
   dentro de la zona alcanzable que muestra la interfaz.
7. Identificar el motor (pestaña Identificación, con R medida con un
   multímetro), aplicar los valores y comparar `ff 0`, `ff 1` y `ff 2` con el
   mismo movimiento: la pestaña Control muestra el error máximo y RMS de cada
   uno. Para comparar con la simulación, grabar un CSV y usar
   `simulacion/simular_base.m`.
