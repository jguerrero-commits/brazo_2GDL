# Guía de pruebas en el brazo

Pasos para probar el proyecto en el hardware, en orden. Cada sección supone
que la anterior ya pasó: si un paso falla, corrígelo antes de seguir. Marca
cada casilla al comprobarla.

Durante todas las pruebas:

- Deja libre el giro de la base y del codo; quita objetos cercanos.
- Ten a mano la tecla `Esc` (o el botón PARO) y el interruptor de la fuente
  del L298N.
- Los cambios de parámetros se pierden al reiniciar si no se guardan
  (`GUARDAR` o "Guardar en la flash").

## 0. Preparación (sin el brazo)

- [ ] Instalar el entorno (ver [README](../README.md)) y pasar las pruebas en
      la PC:
      ```powershell
      python -m pytest interfaz
      cd firmware
      pio test -e pruebas
      ```
- [ ] Cargar el firmware, con la interfaz y cualquier monitor serie cerrados:
      ```powershell
      cd firmware
      pio run -t upload
      ```
      Si se queda en `Connecting....`, mantener pulsado el botón BOOT de la
      placa hasta que empiece a escribir.
- [ ] Medir con regla las longitudes de eje a eje: `L1` (eje de la base al eje
      del codo) y `L2` (eje del codo a la punta).
- [ ] Medir el voltaje de la fuente del L298N. `v_fuente` es ese voltaje menos
      unos 2 V (caída del L298N).

## 1. Firmware base

Con el monitor serie: `pio device monitor` desde `firmware/`. Escribe la
orden y pulsa Enter. Para ver el estado continuamente, `TEL 5`; para
apagarlo, `TEL 0`.

### Comunicación

- [ ] `ID` → `ID BRAZO_2GDL 0.1.0`.
- [ ] `ESTADO` → una línea `T,...` que termina en `APAGADO`.

### Sentidos de la base

La cinemática supone que q1 positivo es giro **antihorario visto desde
arriba**.

- [ ] `PWM 40 500` → la base gira medio segundo en sentido antihorario.
      Si gira al revés: `PAR sentido_motor -1`.
      Si no se mueve: subir a `PWM 60 500` y revisar la fuente y el cableado
      del L298N.
- [ ] `ESTADO` antes y después de `PWM 40 500` → `cuentas` aumenta.
      Si disminuye: `PAR sentido_encoder -1`.
- [ ] `GUARDAR` → `OK GUARDAR`.

### Sensores y servo

- [ ] Con la pestaña de home dentro del sensor, `ESTADO` → `home` = 1; fuera,
      `home` = 0.
- [ ] `SERVO 1500 1000` → el servo va al centro y lo sostiene un segundo.
- [ ] `TEL 5`, luego `SERVO 1460 1000` y `SERVO 1540 1000` → `pot_mV`
      cambia con el pulso. `TEL 0`.

### Seguridad

- [ ] `PWM 40` (sin duración) → la base gira 0.3 s y se detiene sola, con
      `EVENTO TIEMPO_MOTOR`.
- [ ] `PWM 40 2000` y, mientras gira, `PWM -40` → `ERROR ... motor detenido
      antes de invertir` y la base se detiene.
- [ ] `HOLA` → `ERROR orden no valida: HOLA (salidas apagadas)`.
- [ ] (Opcional) Sujetar la base con la mano, sin forzar, y `PWM 50 1000` →
      `EVENTO ATASCO` y modo `FALLA`. `PARO` para salir de la falla.

### Parámetros

- [ ] `PAR` → lista de parámetros con sus intervalos.
- [ ] `PAR pwm_max 80`, `GUARDAR`, reiniciar la placa (botón EN), `PAR` →
      `pwm_max` sigue en 80. Volver a `PAR pwm_max 100` y `GUARDAR`.

## 2. Interfaz

`python -m interfaz`, elegir el puerto y pulsar Conectar.

- [ ] La barra superior muestra `BRAZO_2GDL 0.1.0 · modo APAGADO` y las
      gráficas avanzan.
- [ ] Pestaña Manual: mantener pulsado "Girar +" → la base gira; al soltar,
      se detiene. Lo mismo con "Girar −".
- [ ] Mantener "Girar +" y cambiar de pestaña, o pulsar `Esc` → la base se
      detiene.
- [ ] Mantener "Girar +" y desconectar el cable USB → la base se detiene sola
      en menos de medio segundo. Volver a conectar.
- [ ] **Cuentas por vuelta.** Marcar la posición de la base, girarla 180° con
      los botones y anotar el cambio de cuentas. Debe ser cerca de 313; si no,
      en Parámetros poner `cuentas_vuelta` = 2 × cuentas medidas.
- [ ] Llevar la base sobre el home ("Home: detectado") y pulsar "Fijar cero
      en el home" → "Cero fijado: sí" y q1 = 0.
- [ ] **Límites.** En Parámetros, `q1_max` = 30 y Aplicar cambios. Girar con
      "Girar +" → la base se detiene cerca de 30° con `EVENTO LIMITE`. Volver
      a `q1_max` = 180.
- [ ] Codo: "Aplicar pulso (mantener)" con 1500 → el servo se mueve y el
      potenciómetro cambia.
- [ ] "Grabar CSV" unos segundos y detener → se crean el `.csv` y el `.json`
      con el mismo nombre.

## 3. Lazo cerrado

### Home

- [ ] Pestaña Control, "Buscar home (G28)" → la base gira hacia la pestaña,
      se detiene en ella, llega `EVENTO HOME_OK` y "Cero fijado: sí".
      - Si gira alejándose de la pestaña: PARO, cambiar `home_sentido` y
        repetir.
      - Si aparece `ATASCO`: subir `home_pwm` de 5 en 5.
      - Si pasa la pestaña sin detenerse: revisar el sensor (sección 1).
- [ ] Repetir G28 desde otra posición → la base termina en el mismo punto.

### Primer escalón

- [ ] Ir a la posición 10° (POS) → la base llega a 10° y se queda ahí; en la
      gráfica, q1 sigue a q1_ref. Si aparece `EVENTO SENTIDO`, los sentidos de
      la sección 1 están mal: PARO y corregirlos.
- [ ] Con la base en 10°, empujarla suavemente con la mano → resiste y
      vuelve. PARO la libera.

### Ajuste del PID

Ganancias iniciales: `kp` 30, `ki` 0, `kd` 0.5. Hacer escalones de 10° a 30°
con los botones de paso y observar q1 y el PWM en las gráficas.

- [ ] Subir `kp` hasta que la respuesta sea rápida con poco sobrepaso.
- [ ] Subir `kd` si oscila; bajarlo si el motor zumba o el PWM es ruidoso.
- [ ] Al final, un `ki` pequeño si queda error en reposo.
- [ ] Guardar las ganancias (pestaña Parámetros, "Guardar en la flash").

Si el PWM queda en el máximo durante casi todo el escalón, el escalón es
demasiado grande para juzgar las ganancias: usar uno menor.

### Calibración del codo

q2 = 0 con el eslabón 2 alineado con el eslabón 1; positivo antihorario visto
desde arriba.

- [ ] Pestaña Calibración: pulso 1460, "Sostener el servo en este pulso",
      medir el ángulo con un transportador, escribirlo y "Capturar punto A".
- [ ] Lo mismo con 1540 y "Capturar punto B" → la calibración aparece como
      válida.
- [ ] "Guardar en la flash".
- [ ] Sostener otro pulso (1500) → el q2 mostrado coincide con el
      transportador.

**Ampliar el rango del codo.** `servo_min` = 1450 y `servo_max` = 1550 es el
único intervalo probado y deja poco movimiento al codo. Para ampliarlo, bajar
`servo_min` y subir `servo_max` de 50 en 50 µs, probando cada extremo con el
pulso del codo hasta encontrar el tope sin choques. Luego repetir la
calibración con puntos cerca de los nuevos extremos: entre más separados,
mejor.

- [ ] Control, "Mover también el codo", posición con q1 y q2 → el codo sigue
      a q2_ref en la gráfica.

## 4. Trayectorias

- [ ] En Parámetros, `L1` y `L2` con las medidas de la sección 0, y guardar.
- [ ] Pestaña Movimiento, "Mover articulaciones (G0 A B)" → las dos
      articulaciones arrancan y terminan juntas, llega `EVENTO FIN_MOV` y la
      pestaña Control muestra el error máximo y RMS.
- [ ] "Vista del brazo" → el dibujo gira igual que el brazo real. Si la base
      gira al revés, invertir `sentido_motor` y `sentido_encoder` juntos; si
      es el codo, repetir la calibración con el signo correcto del ángulo.
- [ ] "Rápido (G0)" a un punto de la zona azul → el brazo llega al punto.
      Medir la punta con regla desde el eje de la base: unos pocos mm de
      diferencia son normales (medida de L1, L2 y calibración del codo).
- [ ] "Recta (G1)" → la punta se mueve en línea recta. Con un plumón en la
      punta y una hoja debajo se puede comprobar con una regla.
      - Si se rechaza por velocidad: bajar F o elegir puntos más lejos de la
        base.
      - Si se rechaza por la rama del codo: cambiar el parámetro `codo` o
        moverse antes con G0.
- [ ] Modo clic de la vista: G0 y G1 hacia el punto pulsado.
- [ ] Programa: escribir unas líneas con puntos de la zona azul, por ejemplo
      ```
      G28
      G0 A20 B0      ; cambiar a ángulos dentro del rango del codo
      G1 X.. Y.. F600
      G0 A0 B0
      ```
      y Ejecutar → se ejecutan una tras otra. Detener a la mitad → termina el
      movimiento en curso y no envía las líneas siguientes (`Esc` detiene el
      brazo de inmediato).

## 5. Identificación y prealimentación

### Medidas

- [ ] Medir R con el multímetro entre las terminales del motor, desconectado
      del L298N. Girar un poco el eje y medir otra vez; usar el menor valor.
- [ ] `v_fuente` con el valor de la sección 0.

### Ensayos

Necesitan el cero (G28) y espacio para que la base gire; conviene empezar
desde q1 = 0.

- [ ] Pestaña Identificación, con los valores por defecto (niveles 30 a 70 %,
      800 ms, ida y vuelta) y R, "Ejecutar ensayos" → la base gira en cada
      nivel, ida y vuelta, y aparecen las curvas de velocidad con su ajuste.
- [ ] Revisar el resultado:
      - Las curvas del modelo se encuentran sobre las medidas.
      - τ de decenas de ms.
      - Los niveles con "sin movimiento" están por debajo de la fricción; si
        son la mayoría, usar niveles más altos.
      - Si un ensayo llega al límite de q1, reducir la duración.
- [ ] "Aplicar al firmware" y después guardar en la flash.

### Comparar los modos de control

- [ ] Elegir un movimiento fijo, por ejemplo G0 A0 → G0 A90 → G0 A0, y
      repetirlo con prealimentación 0, 1 y 2 (pestaña Control). Anotar el
      error máximo y RMS de cada uno.

      | Modo | Error máx. [°] | Error RMS [°] |
      |---|---|---|
      | 0 solo PID | | |
      | 1 modelo del motor | | |
      | 2 dinámica inversa | | |

      Lo esperado: 1 y 2 con menos error que 0. La diferencia entre 1 y 2
      aparece cuando el codo se mueve o está lejos de cero, porque cambia la
      inercia vista por la base.

### Simulación

- [ ] Grabar un CSV durante uno de esos movimientos y, en MATLAB:
      ```matlab
      cd simulacion
      simular_base('ruta\telemetria.csv')
      ```
      → la simulación y la medición se parecen. Si difieren mucho, el modelo
      identificado no describe bien el motor: repetir los ensayos con más
      niveles.
