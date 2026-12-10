"""Gráficas en tiempo real de la telemetría."""

from collections import deque

import pyqtgraph as pg
from PySide6.QtCore import Qt

VENTANA_S = 10          # segundos visibles
MUESTRAS = 50 * VENTANA_S

# Una gráfica por fila: título y canales (campo de la telemetría, color).
# Las referencias (*_ref) y la prealimentación (*_ff) se dibujan punteadas.
GRAFICAS = [
    ('Base: q1 [°]', [('q1_ref', 'w'), ('q1', 'y')]),
    ('Base: PWM [%] (total y prealimentación)', [('pwm', 'c'), ('pwm_ff', 'w')]),
    ('Codo: q2 [°]', [('q2_ref', 'w'), ('q2', 'm')]),
    ('Codo: potenciómetro [mV]', [('pot_mV', 'g')]),
]


class Graficas(pg.GraphicsLayoutWidget):
    def __init__(self):
        super().__init__()
        self.t = deque(maxlen=MUESTRAS)
        self.datos = {}
        self.curvas = {}
        self.t0 = None
        primera = None
        for fila, (titulo, canales) in enumerate(GRAFICAS):
            grafica = self.addPlot(row=fila, col=0, title=titulo)
            grafica.showGrid(x=True, y=True, alpha=0.3)
            if len(canales) > 1:
                grafica.addLegend(offset=(5, 5))
            if primera is None:
                primera = grafica
            else:
                grafica.setXLink(primera)
            for campo, color in canales:
                estilo = Qt.DashLine if campo.endswith(('_ref', '_ff')) else Qt.SolidLine
                pluma = pg.mkPen(color, width=2, style=estilo)
                self.curvas[campo] = grafica.plot(pen=pluma, name=campo)
                self.datos[campo] = deque(maxlen=MUESTRAS)
        grafica.setLabel('bottom', 't [s]')

    def agregar(self, muestra):
        t = muestra['ms'] / 1000
        if self.t0 is None or (self.t and t - self.t0 < self.t[-1]):
            self.limpiar()          # primera muestra o el ESP32 se reinició
            self.t0 = t
        self.t.append(t - self.t0)
        for campo, cola in self.datos.items():
            valor = muestra.get(campo)
            cola.append(float(valor) if isinstance(valor, (int, float)) else float('nan'))

    def limpiar(self):
        self.t.clear()
        for cola in self.datos.values():
            cola.clear()
        self.t0 = None

    def refrescar(self):
        t = list(self.t)
        for campo, curva in self.curvas.items():
            curva.setData(t, list(self.datos[campo]), connect='finite')
