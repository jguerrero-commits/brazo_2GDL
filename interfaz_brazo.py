"""Brazo 2 GDL: mando manual y calibración de lectura. Requiere BRAZO_MANUAL_V2.

Instalar: python -m pip install pyserial
Ejecutar: python interfaz_brazo.py
Motor: paro a 300 ms. Servo: botones mientras se pulsan; pruebas de 0.5 s.
El firmware desactiva el servo a 600 ms sin órdenes si la interfaz se interrumpe.
"""

import time
import json
import math
from collections import deque
from pathlib import Path
import tkinter as tk
from tkinter import ttk, messagebox

import serial
from serial.tools import list_ports


def validar_calibracion(puntos):
    if not isinstance(puntos, list) or len(puntos) != 2 or any(p is None for p in puntos):
        raise ValueError('Captura primero las dos referencias físicas.')
    try:
        valores = [{'angulo': float(p['angulo']), 'voltaje': float(p['voltaje'])} for p in puntos]
    except (KeyError, TypeError, ValueError):
        raise ValueError('Datos de calibración inválidos.')
    if any(not math.isfinite(p['angulo']) or not math.isfinite(p['voltaje']) or
           not -360 <= p['angulo'] <= 360 or not 0 <= p['voltaje'] <= 6.6 for p in valores):
        raise ValueError('Valores de calibración fuera de rango.')
    if abs(valores[1]['voltaje'] - valores[0]['voltaje']) < 0.05:
        raise ValueError('Elige referencias más separadas: al menos 0.05 V de diferencia.')
    if abs(valores[1]['angulo'] - valores[0]['angulo']) < 5:
        raise ValueError('Elige dos ángulos físicos separados al menos 5°.')
    return valores


def convertir_angulo(voltaje, puntos):
    a, b = puntos
    if not min(a['voltaje'], b['voltaje']) <= voltaje <= max(a['voltaje'], b['voltaje']):
        return None
    return a['angulo'] + (voltaje - a['voltaje']) * (b['angulo'] - a['angulo']) / (b['voltaje'] - a['voltaje'])


class MovimientoManual:
    """Renueva el movimiento mientras la interfaz responde y recibe datos."""

    def __init__(self, enviar, reloj=time.monotonic):
        self.enviar = enviar
        self.reloj = reloj
        self.orden = 0
        self.ultimo_envio = 0.0
        self.ultimo_paro = float('-inf')

    def iniciar(self, sentido, pwm):
        if sentido not in (-1, 1) or not 1 <= pwm <= 100:
            return False
        if self.orden or self.reloj() - self.ultimo_paro < 0.3:
            return False
        orden = sentido * int(pwm)
        if not self.enviar(f'M,{orden}'):
            return False
        self.orden = orden
        self.ultimo_envio = self.reloj()
        return True

    def detener(self, forzar=False):
        activo = self.orden != 0
        self.orden = 0
        if activo:
            self.ultimo_paro = self.reloj()
        if activo or forzar:
            self.enviar('M,0')

    def actualizar(self, ultima_lectura):
        if not self.orden:
            return
        ahora = self.reloj()
        # No reanudar por sí solo después de una pausa de la interfaz.
        if (ahora - self.ultimo_envio > 0.22 or
                ultima_lectura is None or ahora - ultima_lectura > 0.5):
            self.detener()
            return
        if ahora - self.ultimo_envio >= 0.1:
            if self.enviar(f'M,{self.orden}'):
                self.ultimo_envio = self.reloj()
            else:
                self.detener()


class InterfazBrazo:
    def __init__(self, ventana):
        self.ventana = ventana
        ventana.title('Brazo de 2 GDL — manual sin mantenimiento del servo')
        ventana.geometry('940x760')
        ventana.minsize(760, 600)
        self.conexion = None
        self.buffer_rx = bytearray()
        self.ultima_lectura = None
        self.firmware_listo = False
        self.cerrando = False
        self.grados_por_cuenta = 180.0 / 313.0
        self.motor = MovimientoManual(self.enviar)
        self.servo_habilitado = False
        self.fin_prueba_servo = 0.0
        self.ultimo_hello = 0.0
        self.ultimo_pot = None
        self.ultimo_pot_t = None
        self.muestras_pot = deque(maxlen=20)
        self.servo_sentido = 0
        self.ultimo_paso_servo = 0.0
        self.ultimo_cambio_servo = float('-inf')
        self.pulso_enviado = None
        self.referencias = [None, None]
        self.calibracion = None
        self.archivo_calibracion = Path(__file__).resolve().with_name('calibracion_servo.json')

        ttk.Label(ventana, text='Brazo robótico de 2 GDL',
                  font=('Segoe UI', 20, 'bold')).pack(pady=(15, 5))
        self.estado = tk.StringVar(value='Puerto cerrado')
        ttk.Label(ventana, textvariable=self.estado).pack(pady=(0, 10))

        barra = ttk.Frame(ventana)
        barra.pack(fill='x', padx=20, pady=5)
        ttk.Label(barra, text='Puerto:').pack(side='left', padx=5)
        self.puerto = tk.StringVar()
        self.selector_puerto = ttk.Combobox(
            barra, textvariable=self.puerto, state='readonly', width=15)
        self.selector_puerto.pack(side='left', padx=5)
        self.boton_actualizar = ttk.Button(
            barra, text='Actualizar', command=self.actualizar_puertos)
        self.boton_actualizar.pack(side='left', padx=5)
        self.boton_conectar = ttk.Button(
            barra, text='Conectar', command=self.cambiar_conexion)
        self.boton_conectar.pack(side='left', padx=5)

        self.pestanas = ttk.Notebook(ventana)
        self.pestanas.pack(fill='both', expand=True, padx=20, pady=10)
        manual_tab = ttk.Frame(self.pestanas)
        lienzo = tk.Canvas(manual_tab, highlightthickness=0)
        barra_vertical = ttk.Scrollbar(manual_tab, orient='vertical', command=lienzo.yview)
        lienzo.configure(yscrollcommand=barra_vertical.set)
        barra_vertical.pack(side='right', fill='y')
        lienzo.pack(side='left', fill='both', expand=True)
        self.manual = ttk.Frame(lienzo, padding=12)
        contenido = lienzo.create_window((0, 0), window=self.manual, anchor='nw')
        self.manual.bind('<Configure>', lambda e: lienzo.configure(scrollregion=lienzo.bbox('all')))
        lienzo.bind('<Configure>', lambda e: lienzo.itemconfigure(contenido, width=e.width))
        self.tab_calibracion = ttk.Frame(self.pestanas, padding=15)
        self.control = ttk.Frame(self.pestanas, padding=15)
        self.pestanas.add(manual_tab, text='Movimiento manual')
        #self.pestanas.add(self.tab_calibracion, text='Calibración servo')
        self.pestanas.add(self.control, text='Control')
        ttk.Label(self.control, text='Reservado para añadir el control.').pack(anchor='w')
        indicadores = ttk.LabelFrame(self.manual, text='Posición de la base', padding=10)
        indicadores.pack(fill='x', pady=(0, 10))
        self.cuentas_texto = tk.StringVar(value='Cuentas: —')
        self.angulo_texto = tk.StringVar(value='Ángulo estimado: —')
        self.home_texto = tk.StringVar(value='Home: sin lectura')
        ttk.Label(indicadores, textvariable=self.cuentas_texto,
                  font=('Segoe UI', 12)).pack(anchor='w')
        ttk.Label(indicadores, textvariable=self.angulo_texto,
                  font=('Segoe UI', 22, 'bold')).pack(anchor='w')
        ttk.Label(indicadores, textvariable=self.home_texto).pack(anchor='w')
        ttk.Button(indicadores, text='Fijar cero de base en home',
                   command=self.fijar_cero).pack(anchor='w', pady=(4, 0))

        mandos = ttk.LabelFrame(self.manual, text='Motor de la base — lazo abierto', padding=10)
        mandos.pack(fill='x', pady=(0, 10))
        fila_pwm = ttk.Frame(mandos)
        fila_pwm.pack(fill='x')
        self.pwm = tk.DoubleVar(value=80)
        self.pwm_texto = tk.StringVar(value='PWM: 80 %')
        ttk.Label(fila_pwm, textvariable=self.pwm_texto, width=13).pack(side='left')
        self.deslizador = ttk.Scale(
            fila_pwm, from_=0, to=100, variable=self.pwm,
            command=self.actualizar_pwm)
        self.deslizador.pack(side='left', fill='x', expand=True, padx=10)

        fila_botones = ttk.Frame(mandos)
        fila_botones.pack(fill='x', pady=10)
        self.boton_menos = ttk.Button(fila_botones, text='Sentido − (mantener)', takefocus=False)
        self.boton_mas = ttk.Button(fila_botones, text='Sentido + (mantener)', takefocus=False)
        self.boton_menos.pack(side='left', expand=True, fill='x', padx=(0, 5))
        self.boton_mas.pack(side='left', expand=True, fill='x', padx=(5, 0))
        for boton, sentido in ((self.boton_menos, -1), (self.boton_mas, 1)):
            boton.bind('<ButtonPress-1>', lambda evento, s=sentido: self.iniciar_movimiento(s))
            boton.bind('<Leave>', self.detener_movimiento)
            boton.state(['disabled'])

        tk.Button(mandos, text='PARAR TODO  ·  también Esc o espacio',
                  bg='#b3261e', fg='white', activebackground='#8c1d18',
                  activeforeground='white', font=('Segoe UI', 12, 'bold'),
                  command=lambda: self.detener_movimiento(forzar=True, motivo='botón PARAR TODO')).pack(fill='x')
        self.movimiento_texto = tk.StringVar(value='Motor: orden de paro')
        ttk.Label(mandos, textvariable=self.movimiento_texto).pack(anchor='w', pady=(6, 0))
        ttk.Label(mandos, text='Suelta el botón para parar. El home solo indica detección.').pack(anchor='w')
        self.pot_texto = tk.StringVar(
            value="Servo — potenciómetro: esperando lectura"
        )
        ttk.Label(
            self.manual,
            textvariable=self.pot_texto,
            font=("Segoe UI", 12)
        ).pack(anchor="w")

        self.angulo_servo_texto = tk.StringVar(value='Ángulo servo: --')
        ttk.Label(self.manual, textvariable=self.angulo_servo_texto,
                  font=('Segoe UI', 14, 'bold')).pack(anchor='w', pady=4)
        mandos_servo = ttk.LabelFrame(self.manual, text='Servo — mando de posición', padding=8)
        mandos_servo.pack(fill='x', pady=5)
        self.servo_us = tk.StringVar(value='1500')
        ttk.Label(mandos_servo, text='Pulso (µs):').grid(row=0, column=0, padx=4)
        ttk.Spinbox(mandos_servo, from_=1000, to=2000, increment=10,
                    textvariable=self.servo_us, width=7).grid(row=0, column=1, padx=4)
        ttk.Button(mandos_servo, text='Enviar: 0.5 s',
                   command=lambda: self.probar_servo(f'S,{self.servo_us.get()}')).grid(row=0, column=2, padx=4)
        ttk.Button(mandos_servo, text='Centro: 0.5 s', command=self.probar_servo).grid(row=0, column=3, padx=4)
        self.botones_servo = []
        for columna, sentido, texto in ((1, -1, 'Servo − (pulsado)'), (2, 1, 'Servo + (pulsado)')):
            boton = ttk.Button(mandos_servo, text=texto, takefocus=False)
            boton.grid(row=1, column=columna, pady=5, padx=3)
            boton.bind('<ButtonPress-1>', lambda e, s=sentido: self.iniciar_servo_manual(s))
            boton.bind('<Leave>', self.soltar_servo)
            self.botones_servo.append(boton)
        ttk.Button(mandos_servo, text='Desactivar señal', command=self.desactivar_servo).grid(row=1, column=3, pady=5)
        self.estado_servo = tk.StringVar(value='Servo: señal desactivada')
        ttk.Label(mandos_servo, textvariable=self.estado_servo).grid(row=2, column=0, columnspan=4, sticky='w')
        ttk.Label(mandos_servo, text='Al soltar se desactiva la señal. Avance: 20 µs cada 100 ms').grid(
            row=3, column=0, columnspan=4, sticky='w')
        self.limite_servo_min = tk.StringVar(value='1450')
        self.limite_servo_max = tk.StringVar(value='1550')
        limites = ttk.Frame(mandos_servo)
        limites.grid(row=4, column=0, columnspan=4, sticky='w', pady=5)
        ttk.Label(limites, text='Límites de mando (µs):').pack(side='left')
        ttk.Entry(limites, textvariable=self.limite_servo_min, width=6).pack(side='left', padx=4)
        ttk.Entry(limites, textvariable=self.limite_servo_max, width=6).pack(side='left', padx=4)
        ttk.Label(mandos_servo, text='Inicio limitado al intervalo que ya probaste; estos límites no son topes físicos detectados.').grid(
            row=5, column=0, columnspan=4, sticky='w')

        ttk.Label(
            self.manual,
            text="Mensajes recibidos:",
            font=("Segoe UI", 11, "bold")
        ).pack(anchor="w", pady=(10, 5))

        self.consola = tk.Text(
            self.manual,
            height=7,
            state="disabled",
            font=("Consolas", 10),
            wrap="word"
        )
        self.consola.pack(fill="both", expand=True)

        ventana.bind_all('<ButtonRelease-1>', self.detener_movimiento, add='+')
        ventana.bind_all('<ButtonRelease-1>', self.soltar_servo, add='+')
        ventana.bind('<Escape>', lambda e: self.detener_movimiento(forzar=True, motivo='tecla Escape'))
        ventana.bind('<space>', lambda e: self.detener_movimiento(forzar=True, motivo='tecla espacio'))
        ventana.bind('<FocusOut>', self.revisar_foco, add='+')
        ventana.bind('<Unmap>', self.al_ocultar, add='+')
        self.pestanas.bind('<<NotebookTabChanged>>', self.detener_movimiento)
        self.pestanas.bind('<<NotebookTabChanged>>', self.soltar_servo, add='+')
        ventana.protocol('WM_DELETE_WINDOW', self.cerrar)
        self.crear_calibracion()
        self.cargar_calibracion()
        self.actualizar_puertos()
        ventana.after(50, self.leer_serial)
    def probar_servo(self, orden='SERVO_CENTRO'):
        self.soltar_servo()
        if not self.disponible():
            messagebox.showwarning('Servo', 'Conecta el ESP32 y espera a que indique listo.')
            return
        nombres = {'SERVO_CENTRO': 1500, 'SERVO_1450': 1450, 'SERVO_1550': 1550}
        try:
            pulso = nombres[orden] if orden in nombres else int(orden.split(',', 1)[1])
            minimo, maximo = self.limites_servo()
            if not minimo <= pulso <= maximo:
                raise ValueError
        except (ValueError, IndexError):
            messagebox.showwarning('Servo', 'La orden debe estar entre tus límites. Los límites deben cumplir 1000 ≤ mínimo < máximo ≤ 2000 µs.')
            return
        # Un único envío de posición, sin orden de centro posterior.
        if self.enviar(f'S,{pulso}'):
            self.pulso_enviado = pulso
            self.ultimo_cambio_servo = time.monotonic()
            self.servo_us.set(str(pulso))
            self.servo_habilitado = True
            self.fin_prueba_servo = time.monotonic() + 0.5
            self.estado_servo.set(f'Servo: prueba de {pulso} µs durante 0.5 s')

    def limites_servo(self):
        minimo = int(self.limite_servo_min.get())
        maximo = int(self.limite_servo_max.get())
        if not 1000 <= minimo < maximo <= 2000:
            raise ValueError('Límites inválidos')
        return minimo, maximo

    def iniciar_servo_manual(self, sentido):
        if not self.disponible():
            return 'break'
        if self.pulso_enviado is None:
            messagebox.showinfo('Servo', 'Primero pulsa Centro o Enviar una vez. Después usa Servo − o Servo +. Se avanza desde la última orden, no desde una posición medida.')
            return 'break'
        try:
            minimo, maximo = self.limites_servo()
            if not minimo <= self.pulso_enviado <= maximo:
                raise ValueError
        except ValueError:
            messagebox.showwarning('Servo', 'Revisa los límites y asegúrate de que incluyan la posición ordenada actual.')
            return 'break'
        self.motor.detener()
        self.ventana.focus_set()
        self.servo_sentido = sentido
        self.servo_habilitado = True
        self.fin_prueba_servo = 0.0
        self.ultimo_paso_servo = time.monotonic() - 0.15
        self.avanzar_servo()
        return 'break'

    def soltar_servo(self, evento=None):
        if self.servo_sentido:
            self.desactivar_servo('botón de avance liberado o avance interrumpido')

    def avanzar_servo(self):
        if not self.servo_sentido:
            return
        ahora = time.monotonic()
        if (not self.disponible() or not self.servo_habilitado or
                ahora - self.ultimo_paso_servo > 0.3):
            self.soltar_servo()
            return
        if ahora - self.ultimo_paso_servo < 0.1:
            return
        try:
            minimo, maximo = self.limites_servo()
            if not minimo <= self.pulso_enviado <= maximo:
                raise ValueError
        except (ValueError, TypeError):
            self.soltar_servo()
            return
        pulso = max(minimo, min(maximo, self.pulso_enviado + self.servo_sentido * 40)) # pulso mandado 
        if pulso == self.pulso_enviado:
            self.soltar_servo()
            self.estado_servo.set(f'Servo: límite de mando {pulso} µs; señal desactivada')
            return
        if self.enviar(f'S,{pulso}'):
            self.pulso_enviado = pulso
            self.servo_us.set(str(pulso))
            self.ultimo_paso_servo = self.ultimo_cambio_servo = ahora
            self.estado_servo.set(f'Servo: avanzando, orden {pulso} µs')
        else:
            self.soltar_servo()

    def desactivar_servo(self, motivo='botón Desactivar señal'):
        if self.conexion is not None:
            self.registrar(f'PARO SERVO PC [{time.strftime("%H:%M:%S")}]: {motivo}')
        self.servo_sentido = 0
        self.fin_prueba_servo = 0.0
        self.servo_habilitado = False
        self.estado_servo.set(f'Servo: señal desactivada — {motivo}')
        self.enviar('SERVO_OFF')

    def comprobar_prueba_servo(self):
        if not self.servo_habilitado:
            return
        ahora = time.monotonic()
        if not self.disponible():
            self.desactivar_servo('conexión no lista o sin lecturas recientes del encoder')
            return
        if not self.servo_sentido and ahora >= self.fin_prueba_servo:
            self.desactivar_servo('prueba de 0.5 s terminada')

    def fijar_cero(self):
        if self.disponible():
            self.motor.detener(forzar=True)
            self.enviar('ZERO_HOME')

    def actualizar_pwm(self, _=None):
        self.pwm_texto.set(f'PWM: {round(self.pwm.get())} %')

    def actualizar_puertos(self):
        puertos = [p.device for p in sorted(list_ports.comports())]
        self.selector_puerto['values'] = puertos
        if self.puerto.get() not in puertos:
            self.puerto.set(puertos[0] if puertos else '')
        if not puertos:
            self.estado.set('No se encontraron puertos. Conecta el USB.')

    def cambiar_conexion(self):
        if self.conexion is not None:
            self.desconectar()
            return
        if not self.puerto.get():
            messagebox.showwarning('Puerto', 'Selecciona un puerto.')
            return
        try:
            self.conexion = serial.Serial(self.puerto.get(), 115200,
                                             timeout=0, write_timeout=0.05)
        except (serial.SerialException, OSError) as error:
            messagebox.showerror('No se pudo abrir el puerto',
                                 f'{error}\n\nCierra otros programas que usen ese puerto.')
            return
        self.buffer_rx.clear()
        self.ultima_lectura = None
        self.firmware_listo = False
        self.home_texto.set('Home: esperando lectura')
        self.cuentas_texto.set('Cuentas: —')
        self.angulo_texto.set('Ángulo estimado: —')
        self.boton_conectar.config(text='Desconectar')
        self.selector_puerto.config(state='disabled')
        self.boton_actualizar.config(state='disabled')
        self.estado.set('Puerto abierto; esperando al ESP32...')
        self.detener_movimiento(forzar=True, motivo='inicio de conexión')
        self.enviar('HELLO')
        self.ultimo_hello = time.monotonic()

    def enviar(self, orden):
        if self.conexion is None:
            return False
        try:
            datos = (orden + '\n').encode('ascii')
            if self.conexion.write(datos) != len(datos):
                raise serial.SerialException('Escritura incompleta')
            return True
        except (serial.SerialException, OSError) as error:
            self.registrar(f'Error al enviar: {error}')
            self.desconectar(intentar_paro=False)
            return False

    def desconectar(self, intentar_paro=True):
        # No volver a escribir desde soltar_servo si falló el puerto.
        self.servo_sentido = 0
        self.fin_prueba_servo = 0.0
        self.pulso_enviado = None
        self.muestras_pot.clear()
        self.servo_habilitado = False
        self.estado_servo.set('Servo: señal desactivada')
        if intentar_paro:
            self.detener_movimiento(forzar=True, motivo='cierre de ventana' if self.cerrando else 'desconexión del puerto')
        else:
            # El firmware debe aplicar su propio paro tras 300 ms.
            self.motor.orden = 0
            self.motor.ultimo_paro = time.monotonic()
        conexion, self.conexion = self.conexion, None
        if conexion is not None:
            try:
                conexion.close()
            except (serial.SerialException, OSError):
                pass
        self.buffer_rx.clear()
        self.firmware_listo = False
        self.ultima_lectura = None
        self.home_texto.set('Home: sin conexión')
        self.ultimo_pot = None
        self.ultimo_pot_t = None
        self.pot_texto.set('Potenciómetro: sin conexión')
        self.angulo_servo_texto.set('Ángulo servo: sin lectura')
        self.estado.set('Puerto cerrado')
        self.boton_conectar.config(text='Conectar')
        self.selector_puerto.config(state='readonly')
        self.boton_actualizar.config(state='normal')
        self.actualizar_mandos()

    def disponible(self):
        return (self.conexion is not None and self.firmware_listo and
                self.ultima_lectura is not None and
                time.monotonic() - self.ultima_lectura <= 0.5)

    def iniciar_movimiento(self, sentido):
        self.soltar_servo()
        if not self.disponible():
            return 'break'
        pwm = round(self.pwm.get())
        self.ventana.focus_set()
        if self.motor.iniciar(sentido, pwm):
            self.actualizar_mandos()
        return 'break'

    def detener_movimiento(self, evento=None, forzar=False, motivo='paro solicitado'):
        if forzar and self.conexion is not None:
            self.registrar(f'PARO PC [{time.strftime("%H:%M:%S")}]: {motivo}')
        self.motor.detener(forzar=forzar)
        if forzar:
            self.soltar_servo()
            self.servo_habilitado = False
            self.estado_servo.set(f'Servo: señal desactivada — {motivo}')
            self.enviar('STOP')
        self.actualizar_mandos()

    def actualizar_mandos(self):
        habilitar = self.disponible()
        for boton in (self.boton_menos, self.boton_mas):
            boton.state(['!disabled'] if habilitar else ['disabled'])
        for boton in self.botones_servo:
            boton.state(['!disabled'] if habilitar else ['disabled'])
        self.deslizador.state(['disabled'] if self.motor.orden else ['!disabled'])
        self.movimiento_texto.set(
            f'Motor: orden PWM {self.motor.orden:+d} %' if self.motor.orden
            else 'Motor: orden de paro')

    def revisar_foco(self, evento=None):
        self.ventana.after_idle(self.parar_si_sin_foco)

    def parar_si_sin_foco(self):
        if not self.cerrando and self.ventana.focus_get() is None:
            self.detener_movimiento(forzar=True, motivo='la ventana perdió el foco')

    def al_ocultar(self, evento):
        if evento.widget == self.ventana:
            self.detener_movimiento(forzar=True, motivo='ventana minimizada u ocultada')

    def registrar(self, mensaje):
        self.consola.config(state='normal')
        self.consola.insert('end', mensaje + '\n')
        lineas = int(self.consola.index('end-1c').split('.')[0])
        if lineas > 200:
            self.consola.delete('1.0', f'{lineas - 200 + 1}.0')
        self.consola.see('end')
        self.consola.config(state='disabled')

    def mostrar_mensaje(self, mensaje):
        if mensaje.startswith('SERVO: manteniendo '):
            mensaje = mensaje.replace('SERVO: manteniendo ', 'SERVO: orden recibida ', 1)
        if mensaje.startswith("POT,"):
            try:
                milivoltios = int(mensaje.split(",", 1)[1])
            except ValueError:
                return

            voltaje_adc = milivoltios / 1000.0

            # Dos resistencias iguales: el divisor reduce a la mitad.
            voltaje_pot = voltaje_adc * 2.0
            ahora = time.monotonic()
            if self.ultimo_pot_t is not None and ahora - self.ultimo_pot_t > 0.5:
                self.muestras_pot.clear()
            self.muestras_pot.append((ahora, voltaje_pot))
            ultimas = list(self.muestras_pot)[-5:]
            self.ultimo_pot = sum(v for _, v in ultimas) / len(ultimas)
            self.ultimo_pot_t = ahora
            self.actualizar_angulo_servo()

            self.pot_texto.set(
                f"Servo — D34: {voltaje_adc:.3f} V"
                f" | Potenciómetro filtrado ≈ {self.ultimo_pot:.3f} V"
            )
            return
        if mensaje.startswith('ENC,'):
            partes = mensaje.split(',')
            if len(partes) == 3:
                try:
                    int(partes[1])
                    cuentas = int(partes[2])
                except ValueError:
                    pass
                else:
                    self.ultima_lectura = time.monotonic()
                    self.cuentas_texto.set(f'Cuentas: {cuentas}')
                    self.angulo_texto.set(
                        f'Ángulo estimado: {cuentas * self.grados_por_cuenta:.2f}°')
                    return
        if mensaje == 'BRAZO_MANUAL_V2':
            self.soltar_servo()
            self.pulso_enviado = None
            self.muestras_pot.clear()
            self.motor.detener()
            self.firmware_listo = True
            self.home_texto.set('Home: esperando lectura')
            self.servo_habilitado = False
            self.estado_servo.set('Servo: señal desactivada')
        elif mensaje.startswith('MOTOR: detenido'):
            self.motor.detener()
        elif mensaje == 'SERVO: detenido por tiempo':
            self.soltar_servo()
            self.servo_habilitado = False
            self.estado_servo.set('Servo: desactivado por falta de comunicación')
        elif mensaje.startswith('ERROR:'):
            self.registrar(mensaje)
            self.detener_movimiento(forzar=True, motivo='error informado por el ESP32')
            self.firmware_listo = False
        elif mensaje == 'HOME: pestana detectada':
            self.home_texto.set('Home: pestaña detectada')
        elif mensaje == 'HOME: fuera de referencia':
            self.home_texto.set('Home: fuera de referencia')
        self.registrar(mensaje)

    def leer_serial(self):
        if self.cerrando:
            return
        # Revisar antes de leer: una pausa larga no debe reanudar el motor.
        self.motor.actualizar(self.ultima_lectura)
        self.comprobar_prueba_servo()
        self.avanzar_servo()
        if self.conexion is not None:
            try:
                disponibles = self.conexion.in_waiting
                if disponibles:
                    self.buffer_rx.extend(self.conexion.read(min(disponibles, 4096)))
                for _ in range(50):
                    if b'\n' not in self.buffer_rx:
                        break
                    linea, _, resto = self.buffer_rx.partition(b'\n')
                    self.buffer_rx = bytearray(resto)
                    mensaje = linea.decode('utf-8', errors='replace').strip()
                    if mensaje:
                        self.mostrar_mensaje(mensaje)
                if len(self.buffer_rx) > 8192:
                    self.buffer_rx.clear()
                    self.detener_movimiento(forzar=True, motivo='datos recibidos sin delimitador; búfer excedido')
                    self.registrar('Se descartaron datos demasiado largos.')
            except (serial.SerialException, OSError) as error:
                self.registrar(f'Conexión interrumpida: {error}')
                self.desconectar()
        if self.conexion is not None:
            if self.disponible():
                self.estado.set(f'Conectado a {self.puerto.get()} — listo')
            elif not self.firmware_listo:
                self.estado.set('Esperando firmware BRAZO_MANUAL_V2...')
                if time.monotonic() - self.ultimo_hello > 0.5:
                    self.ultimo_hello = time.monotonic()
                    self.enviar('HELLO')
            else:
                self.estado.set('Sin lecturas recientes del ESP32; movimiento deshabilitado')
        self.actualizar_mandos()
        self.ventana.after(50, self.leer_serial)

    def crear_calibracion(self):
        ttk.Label(self.tab_calibracion, text='Calibración del ángulo medido del servo',
                  font=('Segoe UI', 16, 'bold')).pack(anchor='w', pady=(0, 10))
        ttk.Label(self.tab_calibracion, wraplength=680, justify='left', text=(
            'Usa dos posiciones con ángulos físicos conocidos respecto a la misma referencia. '
            'No deduzcas esos ángulos de los microsegundos. Puedes definir como 0° una posición '
            'marcada y medir otra con un transportador o una referencia mecánica conocida. '
            'Captura ambas con la alimentación definitiva y el mismo montaje. '
            'Suelta el botón y espera al menos 1.5 segundos con el brazo quieto antes de cada captura; '
            'se promedian varias lecturas.')).pack(anchor='w')
        self.angulos_cal = [tk.StringVar(), tk.StringVar()]
        self.capturas_texto = [tk.StringVar(value='Sin capturar'), tk.StringVar(value='Sin capturar')]
        for i in range(2):
            fila = ttk.LabelFrame(self.tab_calibracion, text=f'Referencia {i + 1}', padding=10)
            fila.pack(fill='x', pady=10)
            ttk.Label(fila, text='Ángulo físico (°):').pack(side='left', padx=4)
            ttk.Entry(fila, textvariable=self.angulos_cal[i], width=9).pack(side='left', padx=4)
            ttk.Button(fila, text='Capturar voltaje actual',
                       command=lambda indice=i: self.capturar_referencia(indice)).pack(side='left', padx=8)
            ttk.Label(fila, textvariable=self.capturas_texto[i]).pack(side='left', padx=4)
        ttk.Button(self.tab_calibracion, text='Guardar calibración',
                   command=self.guardar_calibracion).pack(anchor='w', pady=8)
        self.cal_estado = tk.StringVar(value='Sin calibración: el mando en microsegundos ya funciona.')
        ttk.Label(self.tab_calibracion, textvariable=self.cal_estado, wraplength=680).pack(anchor='w', pady=8)
        ttk.Label(self.tab_calibracion, textvariable=self.pot_texto).pack(anchor='w', pady=5)
        ttk.Label(self.tab_calibracion, textvariable=self.angulo_servo_texto,
                  font=('Segoe UI', 16, 'bold')).pack(anchor='w', pady=5)
        ttk.Label(self.tab_calibracion, wraplength=680, text=(
            'La interpolación es lineal entre tus dos referencias. Fuera de ese intervalo '
            'se indica fuera de calibración. Guardar no mueve el servo ni activa control externo. '
            'PARAR desactiva señales; no corta físicamente la alimentación.')).pack(anchor='w', pady=15)
        ttk.Button(self.tab_calibracion, text='PARAR TODO',
                   command=lambda: self.detener_movimiento(forzar=True, motivo='botón PARAR TODO en calibración')).pack(anchor='w')

    def capturar_referencia(self, indice):
        if (not self.disponible() or self.ultimo_pot_t is None or
                time.monotonic() - self.ultimo_pot_t > 0.5):
            messagebox.showwarning('Calibración', 'Espera una lectura reciente del potenciómetro.')
            return
        ahora = time.monotonic()
        muestras = [(t, v) for t, v in self.muestras_pot if ahora - t <= 1.3]
        if (self.servo_sentido or ahora - self.ultimo_cambio_servo < 1.2 or
                len(muestras) < 10 or muestras[-1][0] - muestras[0][0] < 0.8):
            messagebox.showinfo('Calibración', 'Suelta el botón, espera al menos 1.5 segundos con el brazo quieto y vuelve a capturar.')
            return
        voltajes = [v for _, v in muestras]
        if max(voltajes) - min(voltajes) > 0.02:
            messagebox.showwarning('Calibración', 'La lectura varía más de 0.02 V. Espera a que el brazo y la lectura se estabilicen antes de capturar.')
            return
        voltaje_captura = sum(voltajes) / len(voltajes)
        try:
            angulo = float(self.angulos_cal[indice].get().replace(',', '.'))
            if not math.isfinite(angulo) or not -360 <= angulo <= 360:
                raise ValueError
        except ValueError:
            messagebox.showwarning('Calibración', 'Escribe el ángulo físico conocido en grados.')
            return
        self.referencias[indice] = {'angulo': angulo, 'voltaje': voltaje_captura}
        self.capturas_texto[indice].set(f'{angulo:g}° → {voltaje_captura:.3f} V')
        self.cal_estado.set('Referencia capturada. Captura ambas y pulsa Guardar calibración.')

    def guardar_calibracion(self):
        try:
            cal = validar_calibracion(self.referencias)
            # Impedir guardar una captura antigua tras editar el ángulo de su casilla.
            for i, punto in enumerate(cal):
                escrito = float(self.angulos_cal[i].get().replace(',', '.'))
                if escrito != punto['angulo']:
                    raise ValueError('Cambiaste un ángulo: vuelve a capturar esa referencia.')
            temporal = self.archivo_calibracion.with_suffix('.tmp')
            temporal.write_text(json.dumps({'version': 1, 'puntos': cal}, indent=2), encoding='utf-8')
            temporal.replace(self.archivo_calibracion)
        except (ValueError, TypeError, OSError) as error:
            messagebox.showerror('Calibración', str(error))
            return
        self.calibracion = cal
        self.cal_estado.set('Calibración guardada. Se cargará al abrir esta interfaz.')
        self.actualizar_angulo_servo()

    def cargar_calibracion(self):
        if not self.archivo_calibracion.exists():
            return
        try:
            data = json.loads(self.archivo_calibracion.read_text(encoding='utf-8'))
            if data.get('version') != 1:
                raise ValueError('Versión de calibración desconocida')
            self.calibracion = validar_calibracion(data['puntos'])
            self.referencias = [dict(p) for p in self.calibracion]
            for i, punto in enumerate(self.calibracion):
                self.angulos_cal[i].set(str(punto['angulo']))
                self.capturas_texto[i].set(f"{punto['angulo']:g}° → {punto['voltaje']:.3f} V")
            self.cal_estado.set('Calibración guardada cargada; válida para el mismo montaje y alimentación.')
        except (ValueError, KeyError, TypeError, AttributeError, OSError) as error:
            self.calibracion = None
            self.registrar(f'No se cargó la calibración: {error}')

    def actualizar_angulo_servo(self):
        if self.calibracion is None:
            self.angulo_servo_texto.set('Ángulo servo: sin calibrar')
        elif self.ultimo_pot is None:
            self.angulo_servo_texto.set('Ángulo servo: sin lectura')
        else:
            angulo = convertir_angulo(self.ultimo_pot, self.calibracion)
            self.angulo_servo_texto.set('Ángulo servo: fuera de calibración' if angulo is None
                                      else f'Ángulo servo estimado: {angulo:.1f}°')

    def cerrar(self):
        self.cerrando = True
        self.desconectar()
        self.ventana.destroy()


if __name__ == '__main__':
    ventana = tk.Tk()
    interfaz = InterfazBrazo(ventana)
    ventana.mainloop()
