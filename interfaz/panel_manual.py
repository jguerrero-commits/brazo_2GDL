"""Mando manual: base en lazo abierto y pulsos al servo del codo.

Los botones se mantienen pulsados: mientras tanto se repite la orden antes de
que caduque en el firmware; al soltar se envía la orden de paro.
"""

from PySide6.QtCore import Qt, QTimer
from PySide6.QtWidgets import (QFormLayout, QGroupBox, QHBoxLayout, QLabel,
                               QPushButton, QSlider, QSpinBox, QVBoxLayout)

from .panel_base import PanelMando

RENOVAR_PWM_MS = 100     # el firmware detiene la base a los 300 ms sin orden
RENOVAR_SERVO_MS = 200   # y quita los pulsos del servo a los 600 ms


class PanelManual(PanelMando):
    def __init__(self, enviar):
        super().__init__()
        self.enviar = enviar
        self.sentido = 0

        # --- Base ---
        self.pwm = QSlider(Qt.Horizontal)
        self.pwm.setRange(0, 100)
        self.pwm.setValue(40)
        self.texto_pwm = QLabel()
        self.pwm.valueChanged.connect(lambda v: self.texto_pwm.setText(f'{v} %'))
        self.texto_pwm.setText(f'{self.pwm.value()} %')
        fila_pwm = QHBoxLayout()
        fila_pwm.addWidget(QLabel('PWM'))
        fila_pwm.addWidget(self.pwm)
        fila_pwm.addWidget(self.texto_pwm)

        self.boton_menos = QPushButton('◀  Girar −')
        self.boton_mas = QPushButton('Girar +  ▶')
        fila_giro = QHBoxLayout()
        for boton, sentido in ((self.boton_menos, -1), (self.boton_mas, 1)):
            boton.setAutoRepeat(False)
            boton.pressed.connect(lambda s=sentido: self._iniciar_giro(s))
            boton.released.connect(self._parar_giro)
            fila_giro.addWidget(boton)
        self.boton_cero = QPushButton('Fijar cero en el home')
        self.boton_cero.clicked.connect(lambda: self.enviar('CERO'))

        self.q1 = QLabel('—')
        self.q1.setStyleSheet('font-size: 22px; font-weight: bold')
        self.cuentas = QLabel('—')
        self.home = QLabel('—')
        self.cero = QLabel('—')
        datos_base = QFormLayout()
        datos_base.addRow('q1:', self.q1)
        datos_base.addRow('Cuentas:', self.cuentas)
        datos_base.addRow('Home:', self.home)
        datos_base.addRow('Cero fijado:', self.cero)

        base = QGroupBox('Base: motor en lazo abierto (mantener pulsado)')
        capa_base = QVBoxLayout(base)
        capa_base.addLayout(datos_base)
        capa_base.addLayout(fila_pwm)
        capa_base.addLayout(fila_giro)
        capa_base.addWidget(self.boton_cero)
        self.temporizador_base = QTimer(self, interval=RENOVAR_PWM_MS)
        self.temporizador_base.timeout.connect(self._enviar_giro)

        # --- Codo ---
        self.pulso = QSpinBox()
        self.pulso.setRange(1450, 1550)
        self.pulso.setSingleStep(10)
        self.pulso.setValue(1500)
        self.pulso.setSuffix(' µs')
        self.boton_servo = QPushButton('Aplicar pulso (mantener)')
        self.boton_servo.pressed.connect(self._iniciar_servo)
        self.boton_servo.released.connect(self._parar_servo)
        self.servo = QLabel('—')
        self.pot = QLabel('—')
        codo = QGroupBox('Codo: servo')
        capa_codo = QFormLayout(codo)
        capa_codo.addRow('Pulso:', self.pulso)
        capa_codo.addRow(self.boton_servo)
        capa_codo.addRow('Pulso aplicado:', self.servo)
        capa_codo.addRow('Potenciómetro:', self.pot)
        self.temporizador_servo = QTimer(self, interval=RENOVAR_SERVO_MS)
        self.temporizador_servo.timeout.connect(self._enviar_servo)

        capa = QVBoxLayout(self)
        capa.addWidget(base)
        capa.addWidget(codo)
        capa.addStretch()
        self.habilitar(False, None)

    # --- Entradas desde la ventana ---
    def actualizar(self, estado):
        self.q1.setText(f"{estado['q1']:.2f}°")
        self.cuentas.setText(str(estado['cuentas']))
        self.home.setText('detectado' if estado['home'] else 'no')
        self.cero.setText('sí' if estado['cero'] else 'no')
        self.servo.setText(f"{estado['servo_us']} µs" if estado['servo_us'] else 'sin pulsos')
        self.pot.setText(f"{estado['pot_mV']} mV")

    def actualizar_parametros(self, parametros):
        if 'pwm_max' in parametros:
            self.pwm.setMaximum(int(parametros['pwm_max']))
        if 'servo_min' in parametros and 'servo_max' in parametros:
            self.pulso.setRange(int(parametros['servo_min']), int(parametros['servo_max']))

    def habilitar(self, listo, modo):
        # Solo en manual: en HOME o POSICION el firmware rechaza estas órdenes.
        manual = listo and modo in ('APAGADO', 'MANUAL')
        for control in (self.boton_menos, self.boton_mas, self.boton_cero, self.boton_servo):
            control.setEnabled(manual)
        if not manual:
            self.detener()

    def detener(self, avisar=True):
        """Suelta los botones. avisar=False: no envía paro (lo hará la ventana)."""
        if self.sentido and avisar:
            self.enviar('PWM 0')
        if self.temporizador_servo.isActive() and avisar:
            self.enviar('SERVO 0')
        self.sentido = 0
        self.temporizador_base.stop()
        self.temporizador_servo.stop()

    # --- Base ---
    def _iniciar_giro(self, sentido):
        self.sentido = sentido
        self._enviar_giro()
        self.temporizador_base.start()

    def _enviar_giro(self):
        if self.sentido:
            self.enviar(f'PWM {self.sentido * self.pwm.value()}', mostrar=False)

    def _parar_giro(self):
        if self.sentido:
            self.sentido = 0
            self.temporizador_base.stop()
            self.enviar('PWM 0')

    # --- Codo ---
    def _iniciar_servo(self):
        self._enviar_servo()
        self.temporizador_servo.start()

    def _enviar_servo(self):
        self.enviar(f'SERVO {self.pulso.value()}', mostrar=False)

    def _parar_servo(self):
        if self.temporizador_servo.isActive():
            self.temporizador_servo.stop()
            self.enviar('SERVO 0')
