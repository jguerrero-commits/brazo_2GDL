"""Calibración del codo con dos puntos: ángulo medido, pulso y potenciómetro."""

from PySide6.QtCore import QTimer
from PySide6.QtWidgets import (QDoubleSpinBox, QFormLayout, QGroupBox, QHBoxLayout, QLabel,
                               QPushButton, QSpinBox, QVBoxLayout)

from .modelo import calibracion_valida
from .panel_base import PanelMando

RENOVAR_SERVO_MS = 200   # el firmware quita los pulsos a los 600 ms sin orden
AYUDA = ('Sostén el servo en un pulso, mide el ángulo físico con un transportador, '
         'escríbelo y captura el punto A. Repite en otro pulso para el punto B y guarda '
         'en la flash. Mientras más separados estén los puntos, mejor.')


class PanelCalibracion(PanelMando):
    def __init__(self, enviar):
        super().__init__()
        self.enviar = enviar

        ayuda = QLabel(AYUDA)
        ayuda.setWordWrap(True)

        self.pulso = QSpinBox()
        self.pulso.setRange(1450, 1550)
        self.pulso.setSingleStep(10)
        self.pulso.setValue(1500)
        self.pulso.setSuffix(' µs')
        self.boton_sostener = QPushButton('Sostener el servo en este pulso')
        self.boton_sostener.setCheckable(True)
        self.boton_sostener.toggled.connect(self._sostener)
        self.temporizador = QTimer(self, interval=RENOVAR_SERVO_MS)
        self.temporizador.timeout.connect(self._enviar_pulso)
        self.angulo = QDoubleSpinBox()
        self.angulo.setRange(-180, 180)
        self.angulo.setDecimals(1)
        self.angulo.setSuffix('°')
        self.boton_a = QPushButton('Capturar punto A')
        self.boton_b = QPushButton('Capturar punto B')
        self.boton_a.clicked.connect(lambda: self._capturar('A'))
        self.boton_b.clicked.connect(lambda: self._capturar('B'))
        self.boton_guardar = QPushButton('Guardar en la flash')
        self.boton_guardar.clicked.connect(lambda: self.enviar('GUARDAR'))
        botones = QHBoxLayout()
        botones.addWidget(self.boton_a)
        botones.addWidget(self.boton_b)

        mando = QGroupBox('Captura')
        capa_mando = QFormLayout(mando)
        capa_mando.addRow('Pulso:', self.pulso)
        capa_mando.addRow(self.boton_sostener)
        capa_mando.addRow('Ángulo medido:', self.angulo)
        capa_mando.addRow(botones)
        capa_mando.addRow(self.boton_guardar)

        self.pot = QLabel('—')
        self.q2 = QLabel('—')
        self.punto_a = QLabel('—')
        self.punto_b = QLabel('—')
        self.valida = QLabel('—')
        resultado = QGroupBox('Calibración actual')
        capa_resultado = QFormLayout(resultado)
        capa_resultado.addRow('Potenciómetro:', self.pot)
        capa_resultado.addRow('q2 medido:', self.q2)
        capa_resultado.addRow('Punto A:', self.punto_a)
        capa_resultado.addRow('Punto B:', self.punto_b)
        capa_resultado.addRow('Estado:', self.valida)

        capa = QVBoxLayout(self)
        capa.addWidget(ayuda)
        capa.addWidget(mando)
        capa.addWidget(resultado)
        capa.addStretch()
        self.habilitar(False, None)

    def actualizar(self, estado):
        self.pot.setText(f"{estado['pot_mV']} mV")
        q2 = estado.get('q2')
        self.q2.setText('—' if q2 is None or q2 != q2 else f'{q2:.1f}°')

    def actualizar_parametros(self, p):
        if 'servo_min' in p and 'servo_max' in p:
            self.pulso.setRange(int(p['servo_min']), int(p['servo_max']))
        # Los parámetros llegan de uno en uno: se muestra un punto cuando está completo.
        for etiqueta, punto in ((self.punto_a, 'a'), (self.punto_b, 'b')):
            claves = (f'cal_q_{punto}', f'cal_us_{punto}', f'cal_mv_{punto}')
            if all(clave in p for clave in claves):
                q, us, mv = (p[clave] for clave in claves)
                etiqueta.setText(f'{q:g}°  ·  {us:g} µs  ·  {mv:g} mV')
        self.valida.setText('válida' if calibracion_valida(p) else
                            'sin calibrar: hacen falta dos puntos distintos')

    def habilitar(self, listo, modo):
        manual = listo and modo in ('APAGADO', 'MANUAL')
        for control in (self.boton_sostener, self.boton_a, self.boton_b):
            control.setEnabled(manual)
        self.boton_guardar.setEnabled(listo)
        if not manual:
            self.detener()

    def detener(self, avisar=True):
        if self.boton_sostener.isChecked():
            self.boton_sostener.blockSignals(True)
            self.boton_sostener.setChecked(False)
            self.boton_sostener.blockSignals(False)
            self.temporizador.stop()
            if avisar:
                self.enviar('SERVO 0')

    def _sostener(self, activo):
        if activo:
            self._enviar_pulso()
            self.temporizador.start()
        else:
            self.temporizador.stop()
            self.enviar('SERVO 0')

    def _enviar_pulso(self):
        self.enviar(f'SERVO {self.pulso.value()}', mostrar=False)

    def _capturar(self, punto):
        self.enviar(f'CAL {punto} {self.angulo.value():.1f}')
        self.enviar('PAR')
