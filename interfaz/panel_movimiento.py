"""Trayectorias: movimiento articular (G0 A B), a un punto en XY (G0 o G1) y programas."""

from PySide6.QtWidgets import (QComboBox, QDoubleSpinBox, QFormLayout, QGroupBox, QHBoxLayout,
                               QLabel, QPlainTextEdit, QPushButton, QVBoxLayout, QWidget)

from .modelo import rango_q2
from .programa import Programa

EJEMPLO = """\
; Cuadrado de 30 mm. Ajusta las coordenadas a la zona azul de la vista.
G0 X110 Y-15
G1 X140 Y-15 F600
G1 X140 Y15
G1 X110 Y15
G1 X110 Y-15
"""
CLIC = ('Clic en la vista: no mueve', 'Clic en la vista: G0 (articular)',
        'Clic en la vista: G1 (recta)')


def _caja(minimo, maximo, sufijo, decimales=1, valor=0.0):
    caja = QDoubleSpinBox()
    caja.setRange(minimo, maximo)
    caja.setDecimals(decimales)
    caja.setSuffix(sufijo)
    caja.setValue(valor)
    return caja


class PanelMovimiento(QWidget):
    def __init__(self, enviar):
        super().__init__()
        self.enviar = enviar
        self.programa = None

        # --- Articular ---
        self.a = _caja(-180, 180, '°')
        self.b = _caja(-180, 180, '°')
        self.boton_ab = QPushButton('Mover articulaciones (G0 A B)')
        self.boton_ab.clicked.connect(
            lambda: self.enviar(f'G0 A{self.a.value():.2f} B{self.b.value():.2f}'))
        articular = QGroupBox('Articular')
        capa_articular = QFormLayout(articular)
        capa_articular.addRow('q1 (A):', self.a)
        capa_articular.addRow('q2 (B):', self.b)
        capa_articular.addRow(self.boton_ab)

        # --- Cartesiano ---
        self.x = _caja(-500, 500, ' mm', valor=120)
        self.y = _caja(-500, 500, ' mm')
        self.f = _caja(1, 30000, ' mm/min', 0, 600)
        self.boton_g1 = QPushButton('Recta (G1)')
        self.boton_g0 = QPushButton('Rápido (G0)')
        self.boton_g1.clicked.connect(lambda: self._mover_xy(recta=True))
        self.boton_g0.clicked.connect(lambda: self._mover_xy(recta=False))
        self.clic = QComboBox()
        self.clic.addItems(CLIC)
        botones_xy = QHBoxLayout()
        botones_xy.addWidget(self.boton_g1)
        botones_xy.addWidget(self.boton_g0)
        cartesiano = QGroupBox('Punto en XY')
        capa_cartesiano = QFormLayout(cartesiano)
        capa_cartesiano.addRow('X:', self.x)
        capa_cartesiano.addRow('Y:', self.y)
        capa_cartesiano.addRow('F (recta):', self.f)
        capa_cartesiano.addRow(botones_xy)
        capa_cartesiano.addRow(self.clic)

        # --- Programa ---
        self.editor = QPlainTextEdit(EJEMPLO)
        self.boton_ejecutar = QPushButton('Ejecutar')
        self.boton_detener = QPushButton('Detener')
        self.boton_ejecutar.clicked.connect(self._ejecutar)
        self.boton_detener.clicked.connect(self.cancelar_programa)
        self.estado_programa = QLabel('Sin ejecutar')
        self.estado_programa.setWordWrap(True)
        botones_programa = QHBoxLayout()
        botones_programa.addWidget(self.boton_ejecutar)
        botones_programa.addWidget(self.boton_detener)
        programa = QGroupBox('Programa de código G (una línea a la vez)')
        capa_programa = QVBoxLayout(programa)
        capa_programa.addWidget(self.editor)
        capa_programa.addLayout(botones_programa)
        capa_programa.addWidget(self.estado_programa)

        capa = QVBoxLayout(self)
        capa.addWidget(articular)
        capa.addWidget(cartesiano)
        capa.addWidget(programa, stretch=1)
        self.habilitar(False, None)

    # --- Interfaz de panel de mando ---
    def actualizar(self, estado):
        pass

    def actualizar_parametros(self, p):
        if 'q1_min' in p and 'q1_max' in p:
            self.a.setRange(p['q1_min'], p['q1_max'])
        rango = rango_q2(p)
        if rango:
            self.b.setRange(*rango)

    def habilitar(self, listo, modo):
        libre = listo and self.programa is None
        for boton in (self.boton_ab, self.boton_g1, self.boton_g0, self.boton_ejecutar):
            boton.setEnabled(libre)
        self.boton_detener.setEnabled(self.programa is not None)

    def detener(self, avisar=True):
        pass   # no hay órdenes que se repitan; el programa se cancela con PARO

    # --- Entradas desde la ventana ---
    def clic_en_vista(self, x, y):
        self.x.setValue(x)
        self.y.setValue(y)
        indice = self.clic.currentIndex()
        if indice and self.programa is None:
            self._mover_xy(recta=indice == 2)

    def mensaje(self, mensaje):
        if self.programa and self.programa.recibir(mensaje):
            self._enviar_siguiente()
        if self.programa and self.programa.error:
            self.estado_programa.setText('Detenido en la ' + self.programa.error)
            self.programa = None

    def cancelar_programa(self):
        if self.programa:
            self.estado_programa.setText(f'Cancelado en la línea {self.programa.indice + 1}')
        self.programa = None

    # --- Internas ---
    def _mover_xy(self, recta):
        orden = 'G1' if recta else 'G0'
        avance = f' F{self.f.value():.0f}' if recta else ''
        self.enviar(f'{orden} X{self.x.value():.1f} Y{self.y.value():.1f}{avance}')

    def _ejecutar(self):
        self.programa = Programa(self.editor.toPlainText())
        self._enviar_siguiente()

    def _enviar_siguiente(self):
        linea = self.programa.siguiente()
        if linea is None:
            self.estado_programa.setText(f'Terminado: {len(self.programa.lineas)} líneas')
            self.programa = None
            return
        self.estado_programa.setText(
            f'Línea {self.programa.indice + 1} de {len(self.programa.lineas)}: {linea}')
        self.enviar(linea)
