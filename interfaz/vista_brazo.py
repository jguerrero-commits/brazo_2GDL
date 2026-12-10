"""Vista superior del brazo: eslabones, referencia, rastro del efector y zona alcanzable."""

import math
from collections import deque

import pyqtgraph as pg
from PySide6.QtCore import Qt, Signal

from .modelo import directa, zona_alcanzable

RASTRO = 500   # puntos del rastro del efector (10 s a 50 Hz)


def _valido(*valores):
    return all(isinstance(v, (int, float)) and not math.isnan(v) for v in valores)


class VistaBrazo(pg.PlotWidget):
    clic = Signal(float, float)   # punto pulsado [mm]

    def __init__(self):
        super().__init__()
        self.parametros = {}
        self.setAspectLocked(True)
        self.showGrid(x=True, y=True, alpha=0.3)
        self.setLabel('bottom', 'x [mm]')
        self.setLabel('left', 'y [mm]')
        self.alcance = self.plot(pen=pg.mkPen('#666', style=Qt.DashLine))
        self.zona = pg.ScatterPlotItem(size=4, pen=None, brush=pg.mkBrush(70, 130, 220, 140))
        self.addItem(self.zona)
        self.rastro = self.plot(pen=pg.mkPen('g', width=1))
        self.referencia = self.plot(pen=pg.mkPen('w', width=2, style=Qt.DashLine))
        self.brazo = self.plot(pen=pg.mkPen('y', width=6), symbol='o', symbolSize=12,
                               symbolBrush='y')
        self.puntos_rastro = deque(maxlen=RASTRO)
        self.scene().sigMouseClicked.connect(self._pulsado)
        self._dibujar_zona()

    def actualizar_parametros(self, p):
        self.parametros = dict(p)
        self._dibujar_zona()

    def actualizar(self, estado):
        q1, q2 = estado.get('q1'), estado.get('q2')
        if not _valido(q1):
            return
        if _valido(q2):
            codo, efector = directa(self.parametros, q1, q2)
            self.brazo.setData([0, codo[0], efector[0]], [0, codo[1], efector[1]])
            self.puntos_rastro.append(efector)
            self.rastro.setData([p[0] for p in self.puntos_rastro],
                                [p[1] for p in self.puntos_rastro])
        else:   # codo sin calibrar: solo el primer eslabón
            codo, _ = directa(self.parametros, q1, 0)
            self.brazo.setData([0, codo[0]], [0, codo[1]])
        q1_ref, q2_ref = estado.get('q1_ref'), estado.get('q2_ref')
        if _valido(q1_ref, q2_ref):
            codo, efector = directa(self.parametros, q1_ref, q2_ref)
            self.referencia.setData([0, codo[0], efector[0]], [0, codo[1], efector[1]])
        else:
            self.referencia.setData([], [])

    def borrar_rastro(self):
        self.puntos_rastro.clear()
        self.rastro.setData([], [])

    def _dibujar_zona(self):
        p = self.parametros
        r = 1000 * (p.get('L1', 0.08) + p.get('L2', 0.08))
        angulos = [2 * math.pi * k / 120 for k in range(121)]
        self.alcance.setData([r * math.cos(a) for a in angulos], [r * math.sin(a) for a in angulos])
        puntos = zona_alcanzable(p)
        self.zona.setData([x for x, _ in puntos], [y for _, y in puntos])

    def _pulsado(self, evento):
        if evento.button() == Qt.LeftButton:
            punto = self.getPlotItem().vb.mapSceneToView(evento.scenePos())
            self.clic.emit(punto.x(), punto.y())
