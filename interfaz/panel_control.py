"""Lazo cerrado: home, posición, ganancias del PID, prealimentación y error de cada movimiento."""

import math

from PySide6.QtWidgets import (QCheckBox, QComboBox, QDoubleSpinBox, QFormLayout, QGridLayout,
                               QGroupBox, QHBoxLayout, QLabel, QPushButton, QVBoxLayout)

from .modelo import rango_q2
from .panel_base import PanelMando

PASO_GRADOS = 10
GANANCIAS = (('kp', 'Kp [V/rad]'), ('ki', 'Ki [V/(rad·s)]'), ('kd', 'Kd [V·s/rad]'))
MODOS_FF = ('0: solo PID', '1: PID + modelo del motor', '2: PID + dinámica inversa')


def _texto(valor, unidad='°'):
    return '—' if valor is None or (isinstance(valor, float) and math.isnan(valor)) \
        else f'{valor:.2f}{unidad}'


def _caja(minimo, maximo, decimales=1, sufijo='°'):
    caja = QDoubleSpinBox()
    caja.setRange(minimo, maximo)
    caja.setDecimals(decimales)
    caja.setSuffix(sufijo)
    return caja


class PanelControl(PanelMando):
    def __init__(self, enviar):
        super().__init__()
        self.enviar = enviar

        # --- Home ---
        self.boton_home = QPushButton('Buscar home (G28)')
        self.boton_home.clicked.connect(lambda: self.enviar('G28'))
        self.cero = QLabel('—')
        home = QGroupBox('Home')
        capa_home = QHBoxLayout(home)
        capa_home.addWidget(self.boton_home)
        capa_home.addWidget(QLabel('Cero fijado:'))
        capa_home.addWidget(self.cero)
        capa_home.addStretch()

        # --- Posición ---
        self.q1 = _caja(-180, 180)
        self.q2 = _caja(-180, 180)
        self.mover_codo = QCheckBox('Mover también el codo')
        self.nota_codo = QLabel('Calibra el servo en la pestaña Calibración para mover el codo.')
        self.nota_codo.setWordWrap(True)
        self.boton_ir = QPushButton('Ir a la posición (POS)')
        self.boton_ir.clicked.connect(self._ir)
        pasos = QGridLayout()
        self.botones_paso = []
        for columna, (texto, articulacion, paso) in enumerate((
                (f'q1 −{PASO_GRADOS}°', self.q1, -PASO_GRADOS),
                (f'q1 +{PASO_GRADOS}°', self.q1, PASO_GRADOS),
                (f'q2 −{PASO_GRADOS}°', self.q2, -PASO_GRADOS),
                (f'q2 +{PASO_GRADOS}°', self.q2, PASO_GRADOS))):
            boton = QPushButton(texto)
            boton.clicked.connect(lambda _, a=articulacion, p=paso: self._paso(a, p))
            pasos.addWidget(boton, 0, columna)
            self.botones_paso.append(boton)
        posicion = QGroupBox('Posición (escalón de referencia)')
        capa_posicion = QFormLayout(posicion)
        capa_posicion.addRow('q1 deseado:', self.q1)
        capa_posicion.addRow('q2 deseado:', self.q2)
        capa_posicion.addRow(self.mover_codo)
        capa_posicion.addRow(self.nota_codo)
        capa_posicion.addRow(self.boton_ir)
        capa_posicion.addRow(pasos)

        # --- Estado ---
        self.etiquetas = {nombre: QLabel('—') for nombre in ('q1', 'q1_ref', 'error', 'q2', 'q2_ref')}
        medido = QGroupBox('Medición')
        capa_medido = QFormLayout(medido)
        for nombre, texto in (('q1', 'q1:'), ('q1_ref', 'q1 deseado:'), ('error', 'Error q1:'),
                              ('q2', 'q2 (potenciómetro):'), ('q2_ref', 'q2 deseado:')):
            capa_medido.addRow(texto, self.etiquetas[nombre])

        # --- Ganancias ---
        self.ganancias = {}
        ganancias = QGroupBox('PID de la base (se puede ajustar en movimiento)')
        capa_ganancias = QFormLayout(ganancias)
        for nombre, texto in GANANCIAS:
            self.ganancias[nombre] = _caja(0, 1000, 3, '')
            capa_ganancias.addRow(texto, self.ganancias[nombre])
        self.boton_ganancias = QPushButton('Aplicar ganancias')
        self.boton_ganancias.clicked.connect(self._aplicar_ganancias)
        capa_ganancias.addRow(self.boton_ganancias)

        # --- Prealimentación y error de seguimiento ---
        self.ff = QComboBox()
        self.ff.addItems(MODOS_FF)
        self.ff.currentIndexChanged.connect(lambda modo: self.enviar(f'PAR ff {modo}'))
        self.metricas = QLabel('Haz un movimiento G0 o G1 para medir el error.')
        self.metricas.setWordWrap(True)
        self.errores = []          # error de q1 durante el movimiento en curso [°]
        self.moviendo = False
        prealimentacion = QGroupBox('Prealimentación (los valores salen de Identificación)')
        capa_ff = QFormLayout(prealimentacion)
        capa_ff.addRow('Modo:', self.ff)
        capa_ff.addRow(self.metricas)

        capa = QVBoxLayout(self)
        for grupo in (home, posicion, medido, ganancias, prealimentacion):
            capa.addWidget(grupo)
        capa.addStretch()
        self.habilitar(False, None)

    def actualizar(self, estado):
        self.cero.setText('sí' if estado['cero'] else 'no')
        for nombre in ('q1', 'q1_ref', 'q2', 'q2_ref'):
            self.etiquetas[nombre].setText(_texto(estado.get(nombre)))
        error = estado['q1_ref'] - estado['q1'] if not math.isnan(estado['q1_ref']) else None
        self.etiquetas['error'].setText(_texto(error))
        self._medir_movimiento(bool(estado.get('mov')), error)

    def actualizar_parametros(self, p):
        if 'q1_min' in p and 'q1_max' in p:
            self.q1.setRange(p['q1_min'], p['q1_max'])
        rango = rango_q2(p)
        if rango:
            self.q2.setRange(*rango)
        self.mover_codo.setEnabled(rango is not None)
        self.q2.setEnabled(rango is not None)
        self.nota_codo.setVisible(rango is None)
        if rango is None:
            self.mover_codo.setChecked(False)
        for nombre, caja in self.ganancias.items():
            if nombre in p and not caja.hasFocus():
                caja.setValue(p[nombre])
        if 'ff' in p:
            self.ff.blockSignals(True)   # mostrar el valor del firmware sin reenviarlo
            self.ff.setCurrentIndex(int(p['ff']))
            self.ff.blockSignals(False)

    def habilitar(self, listo, modo):
        for control in [self.boton_home, self.boton_ir, self.boton_ganancias, self.ff,
                        *self.botones_paso]:
            control.setEnabled(listo)

    def _medir_movimiento(self, moviendo, error):
        """Acumula el error durante cada trayectoria y lo resume al terminar."""
        if moviendo and not self.moviendo:
            self.errores = []
        if moviendo and error is not None:
            self.errores.append(error)
        if not moviendo and self.moviendo and self.errores:
            maximo = max(abs(e) for e in self.errores)
            rms = math.sqrt(sum(e * e for e in self.errores) / len(self.errores))
            self.metricas.setText(f'Último movimiento ({self.ff.currentText()}): '
                                  f'error máx. {maximo:.2f}°, RMS {rms:.2f}°')
        self.moviendo = moviendo

    def _ir(self):
        if self.mover_codo.isChecked():
            self.enviar(f'POS {self.q1.value():.2f} {self.q2.value():.2f}')
        else:
            self.enviar(f'POS {self.q1.value():.2f}')

    def _paso(self, articulacion, paso):
        if articulacion is self.q2 and not self.mover_codo.isChecked():
            return
        articulacion.setValue(articulacion.value() + paso)
        self._ir()

    def _aplicar_ganancias(self):
        for nombre, caja in self.ganancias.items():
            self.enviar(f'PAR {nombre} {caja.value():g}')
        self.enviar('PAR')
