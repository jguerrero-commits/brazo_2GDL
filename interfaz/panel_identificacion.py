"""Identificación del motor de la base con una serie de ensayos de escalón (EXP)."""

import math

import numpy as np
import pyqtgraph as pg
from PySide6.QtCore import QTimer
from PySide6.QtGui import QFont
from PySide6.QtWidgets import (QCheckBox, QDoubleSpinBox, QFormLayout, QGroupBox, QHBoxLayout,
                               QLabel, QLineEdit, QMessageBox, QPlainTextEdit, QPushButton,
                               QSpinBox, QVBoxLayout)

from .identificacion import ajustar_escalon, ajustar_modelo, parametros_dinamicos, velocidad
from .modelo import inercia_base
from .panel_base import PanelMando
from .programa import FALLAS

PAUSA_MS = 1500   # reposo entre ensayos
AYUDA = ('Cada ensayo aplica un escalón de PWM a la base desde el reposo y registra el encoder '
         'a 500 Hz. Con varios niveles se ajusta v = k_a·q̈ + k_v·q̇ + v_c·sign(q̇). Deja espacio '
         'para que la base gire: con "ida y vuelta" cada nivel se repite en sentido contrario. '
         'R es la resistencia del motor, medida con un multímetro entre sus terminales; con ella '
         'se calculan c y J_r para la dinámica inversa.')
DINAMICA = ('m1', 'm2', 'L1', 'L2')


class PanelIdentificacion(PanelMando):
    def __init__(self, enviar):
        super().__init__()
        self.enviar = enviar
        self.parametros = {}
        self.q2 = float('nan')     # codo medido en la telemetría [°]
        self.activo = False
        self.pendientes = []       # PWM de los ensayos que faltan
        self.en_curso = None       # PWM del ensayo en curso
        self.datos = []            # (t_ms, cuentas) del ensayo en curso
        self.ensayos = []          # (pwm, resultado); resultado None si no hubo movimiento
        self.modelo = None

        ayuda = QLabel(AYUDA)
        ayuda.setWordWrap(True)
        self.niveles = QLineEdit('30 40 50 60 70')
        self.duracion = QSpinBox()
        self.duracion.setRange(200, 2000)
        self.duracion.setSingleStep(100)
        self.duracion.setValue(800)
        self.duracion.setSuffix(' ms')
        self.ida_vuelta = QCheckBox('Ida y vuelta (cada nivel en ambos sentidos)')
        self.ida_vuelta.setChecked(True)
        self.R = QDoubleSpinBox()
        self.R.setRange(0, 100)
        self.R.setDecimals(2)
        self.R.setSuffix(' Ω')
        self.boton_ejecutar = QPushButton('Ejecutar ensayos')
        self.boton_cancelar = QPushButton('Cancelar')
        self.boton_aplicar = QPushButton('Aplicar al firmware')
        self.boton_ejecutar.clicked.connect(self._ejecutar)
        self.boton_cancelar.clicked.connect(self.cancelar)
        self.boton_aplicar.clicked.connect(self._aplicar)
        botones = QHBoxLayout()
        for boton in (self.boton_ejecutar, self.boton_cancelar, self.boton_aplicar):
            botones.addWidget(boton)
        ensayos = QGroupBox('Ensayos')
        capa_ensayos = QFormLayout(ensayos)
        capa_ensayos.addRow('Niveles de PWM [%]:', self.niveles)
        capa_ensayos.addRow('Duración:', self.duracion)
        capa_ensayos.addRow(self.ida_vuelta)
        capa_ensayos.addRow('R del motor:', self.R)
        capa_ensayos.addRow(botones)

        self.grafica = pg.PlotWidget(title='q̇ de la base en cada ensayo [rad/s]')
        self.grafica.showGrid(x=True, y=True, alpha=0.3)
        self.grafica.setLabel('bottom', 't [s]')
        self.grafica.addLegend(offset=(-5, 5))   # esquina superior derecha
        self.grafica.setMinimumHeight(180)
        self.resultados = QPlainTextEdit(readOnly=True)
        self.resultados.setFont(QFont('Consolas', 9))

        capa = QVBoxLayout(self)
        capa.addWidget(ayuda)
        capa.addWidget(ensayos)
        capa.addWidget(self.grafica, stretch=1)
        capa.addWidget(self.resultados, stretch=1)
        self.habilitar(False, None)

    # --- Interfaz de panel de mando ---
    def actualizar(self, estado):
        self.q2 = estado.get('q2', float('nan'))

    def actualizar_parametros(self, parametros):
        self.parametros = parametros

    def habilitar(self, listo, modo):
        self.boton_ejecutar.setEnabled(listo and not self.activo and modo in ('APAGADO', 'MANUAL'))
        self.boton_cancelar.setEnabled(self.activo)
        self.boton_aplicar.setEnabled(listo and not self.activo and self.modelo is not None)

    def mensaje(self, mensaje):
        if self.en_curso is None:
            return
        if mensaje.tipo == 'D':
            self.datos.append(mensaje.datos)
        elif mensaje.tipo == 'FIN':
            self._ensayo_terminado()
            QTimer.singleShot(PAUSA_MS, self._siguiente)
        elif mensaje.tipo == 'ERROR':
            self._abortar(mensaje.datos)
        elif mensaje.tipo == 'EVENTO' and mensaje.datos[0] in FALLAS:
            self._abortar(mensaje.datos[0])

    def cancelar(self):
        self.activo = False
        self.pendientes = []
        self.en_curso = None

    # --- Secuencia de ensayos ---
    def _ejecutar(self):
        try:
            niveles = [abs(float(x)) for x in self.niveles.text().replace(',', ' ').split()]
        except ValueError:
            QMessageBox.warning(self, 'Identificación', 'Escribe los niveles de PWM separados por espacios.')
            return
        self.pendientes = []
        for nivel in niveles:
            self.pendientes += [nivel, -nivel] if self.ida_vuelta.isChecked() else [nivel]
        self.ensayos = []
        self.modelo = None
        self.q2_ensayo = self.q2
        self.grafica.clear()
        self.resultados.setPlainText('Ensayando...')
        self.activo = True
        self._siguiente()

    def _siguiente(self):
        if not self.activo:
            return
        if not self.pendientes:
            self.activo = False
            self.en_curso = None
            self._calcular()
            return
        self.en_curso = self.pendientes.pop(0)
        self.datos = []
        self.enviar(f'EXP {self.en_curso:g} {self.duracion.value()}')

    def _ensayo_terminado(self):
        cuentas_vuelta = self.parametros.get('cuentas_vuelta', 626)
        t = np.array([d[0] for d in self.datos]) / 1000
        q = np.array([d[1] for d in self.datos]) * 2 * math.pi / cuentas_vuelta
        w = velocidad(t, q)
        v = self.en_curso / 100 * self.parametros.get('v_fuente', 10)
        ajuste = ajustar_escalon(t, w) if len(t) else None
        resultado = None if ajuste is None else {'v': v, 'w_final': ajuste[0], 'tau': ajuste[1]}
        self.ensayos.append((self.en_curso, resultado))
        color = pg.intColor(len(self.ensayos) - 1, hues=10)
        self.grafica.plot(t, w, pen=pg.mkPen(color, width=2), name=f'{self.en_curso:+g} %')
        self._mostrar()

    def _abortar(self, motivo):
        self.cancelar()
        self.resultados.appendPlainText(f'\nEnsayos detenidos: {motivo}')

    def _calcular(self):
        self.modelo = ajustar_modelo([resultado for _, resultado in self.ensayos])
        if self.modelo and self.R.value() > 0 and all(k in self.parametros for k in DINAMICA):
            q2 = 0 if math.isnan(self.q2_ensayo) else self.q2_ensayo
            c, J_r = parametros_dinamicos(self.modelo['k_v'], self.modelo['k_a'], self.R.value(),
                                          inercia_base(self.parametros, q2))
            self.modelo.update(c_par=c, J_r=J_r, q2=q2)
        self._mostrar()

    def _aplicar(self):
        for nombre in ('k_v', 'k_a', 'v_c', 'c_par', 'J_r'):
            if nombre in self.modelo:
                self.enviar(f'PAR {nombre} {max(self.modelo[nombre], 0):.5g}')
        self.enviar('PAR')

    def _mostrar(self):
        lineas = ['PWM [%]   v [V]   q̇ final [rad/s]   τ [ms]']
        for pwm, e in self.ensayos:
            if e is None:
                lineas.append(f'{pwm:+7g}            sin movimiento (zona muerta)')
            else:
                lineas.append(f"{pwm:+7g} {e['v']:7.2f} {e['w_final']:12.2f} {1000 * e['tau']:12.0f}")
        m = self.modelo
        if m:
            lineas += ['', f"k_v = {m['k_v']:.3f} V·s/rad    v_c = {m['v_c']:.2f} V",
                       f"k_a = {m['k_a']:.4f} V·s²/rad  (τ = {1000 * m['tau']:.0f} ms)"]
            if 'c_par' in m:
                lineas.append(f"c = R/k_v = {m['c_par']:.2f} V/(N·m)    "
                              f"J_r = {m['J_r']:.5f} kg·m²  (codo en {m['q2']:.0f}°)")
                if m['J_r'] < 0:
                    lineas.append('J_r negativa: el modelo del brazo (m1, m2, L1, L2) no cuadra; '
                                  'se aplicará 0.')
            else:
                lineas.append('Escribe R (y revisa m1, m2, L1, L2) para calcular c y J_r.')
        elif not self.activo and self.ensayos:
            lineas += ['', 'Hacen falta al menos dos niveles con movimiento.']
        self.resultados.setPlainText('\n'.join(lineas))
