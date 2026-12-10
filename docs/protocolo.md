# Protocolo serie

USB a 115200 baud. Cada orden es una línea de texto terminada en `\n` (el `\r`
se ignora). Las órdenes no distinguen mayúsculas; los mensajes del ESP32 son
ASCII, sin acentos.

## Órdenes

| Orden | Efecto | Respuesta |
|---|---|---|
| `ID` | identifica el firmware | `ID BRAZO_2GDL 0.1.0` |
| `CAMPOS` | nombres de las columnas de la telemetría | `CAMPOS ms,cuentas,...` |
| `ESTADO` | una muestra del estado | línea `T,...` |
| `TEL <hz>` | telemetría periódica, 0 a 50 Hz (0 = apagada, al arrancar está apagada) | `OK TEL` |
| `PWM <pct> [ms]` | base en lazo abierto, −100 a 100 %, durante `ms` (300 por defecto, máximo 2000); `PWM 0` la detiene | `OK PWM` |
| `SERVO <us> [ms]` | pulso al servo dentro de `servo_min..servo_max`, durante `ms` (600 por defecto, máximo 2000); `SERVO 0` quita los pulsos | `OK SERVO` |
| `CERO` | fija el cero del encoder; solo con la base detenida sobre el home | `OK CERO` |
| `PARO` | apaga motor y servo y borra la falla | `OK PARO` |
| `PAR` | lista los parámetros | líneas `PAR`, luego `OK PAR` |
| `PAR <nombre> <valor>` | cambia un parámetro (con la base detenida) | `OK PAR` |
| `GUARDAR` | guarda los parámetros en la flash | `OK GUARDAR` |

Si una orden se rechaza, la respuesta es `ERROR <orden>: <motivo>` y el estado
no cambia, salvo un `PWM` en sentido contrario al giro actual, que detiene la
base (`motor detenido antes de invertir`). `PWM 0` y `SERVO 0` siempre se
aceptan. Una orden desconocida o mal escrita apaga todas las salidas:
`ERROR orden no valida: <orden> (salidas apagadas)`.

Para mantener un movimiento manual, la interfaz repite la orden antes de que
caduque (por ejemplo, `PWM 40` cada 100 ms). Si la comunicación se corta, el
brazo se detiene solo.

## Telemetría

```
T,ms,cuentas,q1,pot_mV,home,cero,pwm,servo_us,modo
```

`CAMPOS` devuelve los nombres en el mismo orden. Conviene leer las columnas
por nombre: las fases siguientes agregan campos.

| Campo | Significado |
|---|---|
| `ms` | instante de la muestra [ms] |
| `cuentas` | encoder de la base |
| `q1` | ángulo de la base respecto al cero [°] |
| `pot_mV` | potenciómetro del codo, medido en el pin del ADC [mV] |
| `home` | 1 = pestaña de home detectada |
| `cero` | 1 = el cero ya se fijó y los límites de la base están activos |
| `pwm` | PWM aplicado a la base [%] |
| `servo_us` | pulso aplicado al servo [µs]; 0 = sin pulsos |
| `modo` | `APAGADO`, `MANUAL` o `FALLA` |

## Eventos

El ESP32 los envía cuando ocurren, como `EVENTO <código> <descripción>`.

| Código | Causa | Efecto |
|---|---|---|
| `TIEMPO_MOTOR` | la orden PWM caducó | motor detenido |
| `TIEMPO_SERVO` | la orden SERVO caducó | servo sin pulsos |
| `LIMITE` | la base llegó a `q1_min` o `q1_max` (solo después de `CERO`) | motor detenido |
| `ATASCO` | PWM ≥ 40 % durante 500 ms sin cambio en el encoder | **falla** |
| `ENCODER` | más de 30 000 cuentas (límite del contador de 16 bits) | **falla** |

En falla se apagan todas las salidas y se rechazan las órdenes de movimiento
hasta recibir `PARO`.

## Parámetros

| Nombre | Por defecto | Unidad | Uso |
|---|---|---|---|
| `sentido_motor` | 1 | ±1 | −1 invierte el giro del motor de la base |
| `sentido_encoder` | 1 | ±1 | −1 invierte el signo de las cuentas |
| `cuentas_vuelta` | 626 | cuentas | cuentas del encoder por vuelta de la base (313 por 180° medidas) |
| `q1_min`, `q1_max` | −180, 180 | ° | límites de la base, activos después de `CERO` |
| `pwm_max` | 100 | % | PWM máximo de la base |
| `servo_min`, `servo_max` | 1450, 1550 | µs | pulsos permitidos al servo (intervalo ya probado) |
| `L1`, `L2` | 0.08, 0.08 | m | longitudes de los eslabones (cinemática, fases siguientes) |
| `m1`, `m2` | 0.2, 0.2 | kg | masas de los eslabones (modelo dinámico, fases siguientes) |

Los cambios con `PAR` se pierden al reiniciar si no se envía `GUARDAR`.

**Sentidos.** Con PWM positivo las cuentas deben crecer. Si decrecen, cambiar
`sentido_encoder` (o `sentido_motor`) a −1. Para que q1 positivo sea el giro
antihorario visto desde arriba, como en la cinemática, se invierten los dos.
