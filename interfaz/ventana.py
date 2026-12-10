"""Ventana principal: conexión, paneles, gráficas y consola."""

import time

import serial
from PySide6.QtCore import QEvent, Qt, QTimer
from PySide6.QtGui import QColor, QKeySequence, QShortcut
from PySide6.QtWidgets import (QComboBox, QFileDialog, QHBoxLayout, QLabel, QLineEdit,
                               QMainWindow, QMessageBox, QPlainTextEdit, QPushButton,
                               QSplitter, QTabWidget, QVBoxLayout, QWidget)

from .conexion import Conexion, puertos
from .graficas import Graficas
from .panel_calibracion import PanelCalibracion
from .panel_control import PanelControl
from .panel_identificacion import PanelIdentificacion
from .panel_manual import PanelManual
from .panel_movimiento import PanelMovimiento
from .panel_parametros import PanelParametros
from .protocolo import interpretar
from .registro import Registro
from .vista_brazo import VistaBrazo

FIRMWARE = 'BRAZO_2GDL'
TELEMETRIA_HZ = 20
SIN_TELEMETRIA_S = 1.0
# Respuestas a las órdenes que se repiten durante un movimiento manual.
SILENCIOSAS = {'OK PWM', 'OK SERVO', 'OK TEL', 'OK PAR'}
COLORES = {'ERROR': '#d93025', 'EVENTO': '#e37400', 'ENVIADA': '#888888'}


class Ventana(QMainWindow):
    def __init__(self):
        super().__init__()
        self.setWindowTitle('Brazo 2 GDL')
        self.resize(1250, 780)
        self.conexion = Conexion()
        self.conexion.linea.connect(self.recibir)
        self.conexion.perdida.connect(self._conexion_perdida)
        self.registro = Registro()
        self.campos = []
        self.parametros = {}
        self.firmware = None
        self.modo = None
        self.ultima_muestra = 0.0
        self.ultimo_id = 0.0

        # --- Barra superior ---
        self.selector = QComboBox()
        self.selector.setMinimumWidth(110)
        self.boton_puertos = QPushButton('Actualizar')
        self.boton_conectar = QPushButton('Conectar')
        self.estado = QLabel('Desconectado')
        self.boton_grabar = QPushButton('Grabar CSV')
        self.boton_paro = QPushButton('PARO  (Esc)')
        self.boton_paro.setStyleSheet(
            'background:#b3261e; color:white; font-weight:bold; padding:6px 20px')
        self.boton_puertos.clicked.connect(self._actualizar_puertos)
        self.boton_conectar.clicked.connect(self._conectar)
        self.boton_grabar.clicked.connect(self._grabar)
        self.boton_paro.clicked.connect(self.paro)
        QShortcut(QKeySequence(Qt.Key_Escape), self, activated=self.paro)
        barra = QHBoxLayout()
        for elemento in (QLabel('Puerto:'), self.selector, self.boton_puertos,
                         self.boton_conectar, self.estado):
            barra.addWidget(elemento)
        barra.addStretch()
        barra.addWidget(self.boton_grabar)
        barra.addWidget(self.boton_paro)

        # --- Paneles, consola y gráficas ---
        # Los paneles de mando comparten la interfaz de PanelMando (panel_base.py).
        self.manual = PanelManual(self.enviar)
        self.control = PanelControl(self.enviar)
        self.movimiento = PanelMovimiento(self.enviar)
        self.calibracion = PanelCalibracion(self.enviar)
        self.identificacion = PanelIdentificacion(self.enviar)
        self.mandos = [self.manual, self.control, self.movimiento, self.calibracion,
                       self.identificacion]
        self.ajustes = PanelParametros(self.enviar)
        self.paneles = QTabWidget()
        self.paneles.addTab(self.manual, 'Manual')
        self.paneles.addTab(self.control, 'Control')
        self.paneles.addTab(self.movimiento, 'Movimiento')
        self.paneles.addTab(self.calibracion, 'Calibración')
        self.paneles.addTab(self.identificacion, 'Identificación')
        self.paneles.addTab(self.ajustes, 'Parámetros')
        self.paneles.currentChanged.connect(lambda _: self._soltar())

        self.consola = QPlainTextEdit(readOnly=True)
        self.consola.setMaximumBlockCount(500)
        self.orden = QLineEdit(placeholderText='Orden para el ESP32 (Enter para enviar)')
        self.orden.returnPressed.connect(self._enviar_orden)
        abajo = QWidget()
        capa_abajo = QVBoxLayout(abajo)
        capa_abajo.setContentsMargins(0, 0, 0, 0)
        capa_abajo.addWidget(self.consola)
        capa_abajo.addWidget(self.orden)

        izquierda = QSplitter(Qt.Vertical)
        izquierda.addWidget(self.paneles)
        izquierda.addWidget(abajo)
        izquierda.setSizes([520, 220])
        self.graficas = Graficas()
        self.vista = VistaBrazo()
        self.vista.clic.connect(self.movimiento.clic_en_vista)
        derecha = QTabWidget()
        derecha.addTab(self.graficas, 'Gráficas')
        derecha.addTab(self.vista, 'Vista del brazo')
        cuerpo = QSplitter(Qt.Horizontal)
        cuerpo.addWidget(izquierda)
        cuerpo.addWidget(derecha)
        cuerpo.setSizes([480, 770])

        central = QWidget()
        capa = QVBoxLayout(central)
        capa.addLayout(barra)
        capa.addWidget(cuerpo)
        self.setCentralWidget(central)

        QTimer(self, interval=50, timeout=self.graficas.refrescar).start()
        QTimer(self, interval=200, timeout=self._vigilar).start()
        self._actualizar_puertos()

    # --- Envío y recepción ---
    def enviar(self, orden, mostrar=True):
        if not self.conexion.abierta:
            return False
        if mostrar:
            self._mostrar('> ' + orden, 'ENVIADA')
        return self.conexion.enviar(orden)

    def recibir(self, linea):
        mensaje = interpretar(linea, self.campos)
        if mensaje.tipo == 'T':
            muestra = mensaje.datos
            self.ultima_muestra = time.monotonic()
            self.modo = muestra.get('modo')
            for panel in self.mandos:
                panel.actualizar(muestra)
            self.graficas.agregar(muestra)
            self.vista.actualizar(muestra)
            self.registro.agregar(muestra)
            return
        for panel in self.mandos:
            panel.mensaje(mensaje)
        if mensaje.tipo == 'D':      # datos de un ensayo: los usa el panel de identificación
            return
        if mensaje.tipo == 'CAMPOS':
            self.campos = mensaje.datos
        elif mensaje.tipo == 'ID':
            self._identificado(mensaje.datos)
        elif mensaje.tipo == 'PAR':
            nombre, valor, minimo, maximo = mensaje.datos
            self.parametros[nombre] = valor
            self.ajustes.actualizar_parametro(nombre, valor, minimo, maximo)
            for panel in self.mandos:
                panel.actualizar_parametros(self.parametros)
            self.vista.actualizar_parametros(self.parametros)
            return
        if linea.startswith('T,') or linea in SILENCIOSAS:
            return
        self._mostrar(linea, mensaje.tipo)

    def paro(self):
        self._cancelar()
        self._soltar(avisar=False)
        self.enviar('PARO')

    def _soltar(self, avisar=True):
        """Suelta los mandos que repiten órdenes (botones mantenidos)."""
        for panel in self.mandos:
            panel.detener(avisar)

    def _cancelar(self):
        """Abandona las secuencias en curso (programa, ensayos)."""
        for panel in self.mandos:
            panel.cancelar()

    # --- Conexión ---
    def _actualizar_puertos(self):
        actual = self.selector.currentText()
        self.selector.clear()
        self.selector.addItems(puertos())
        self.selector.setCurrentText(actual)

    def _conectar(self):
        if self.conexion.abierta:
            self._desconectar('desconectado')
            return
        puerto = self.selector.currentText()
        if not puerto:
            QMessageBox.warning(self, 'Puerto', 'Conecta el ESP32 por USB y pulsa Actualizar.')
            return
        try:
            self.conexion.abrir(puerto)
        except (serial.SerialException, OSError) as error:
            QMessageBox.critical(self, 'No se pudo abrir el puerto',
                                 f'{error}\n\nCierra otros programas que usen ese puerto.')
            return
        self.firmware = None
        self.campos = []
        self.boton_conectar.setText('Desconectar')
        self.selector.setEnabled(False)
        self.boton_puertos.setEnabled(False)
        self.enviar('ID')
        self.ultimo_id = time.monotonic()

    def _identificado(self, texto):
        if not texto.startswith(FIRMWARE):
            self._mostrar(f'Firmware desconocido: {texto}', 'ERROR')
            return
        self.firmware = texto
        self.enviar('CAMPOS')
        self.enviar('PAR')
        self.enviar(f'TEL {TELEMETRIA_HZ}')

    def _desconectar(self, motivo):
        if self.conexion.abierta and self.firmware:
            self.paro()
        self.conexion.cerrar()
        self.firmware = None
        self.boton_conectar.setText('Conectar')
        self.selector.setEnabled(True)
        self.boton_puertos.setEnabled(True)
        self._mostrar(f'Puerto cerrado: {motivo}', 'EVENTO')

    def _conexion_perdida(self, motivo):
        self._cancelar()
        self._soltar(avisar=False)
        self._desconectar(motivo)

    def _vigilar(self):
        ahora = time.monotonic()
        abierta = self.conexion.abierta
        identificado = abierta and self.firmware is not None
        listo = identificado and ahora - self.ultima_muestra < SIN_TELEMETRIA_S
        for panel in self.mandos:
            panel.habilitar(listo, self.modo)
        self.ajustes.habilitar(identificado)
        # Muchas placas se reinician al abrir el puerto: se pregunta hasta que responda.
        if abierta and not identificado and ahora - self.ultimo_id > 0.5:
            self.enviar('ID', mostrar=False)
            self.ultimo_id = ahora
        if not abierta:
            texto = 'Desconectado'
        elif not identificado:
            texto = f'Esperando firmware {FIRMWARE}...'
        elif not listo:
            texto = f'{self.firmware} · sin telemetría'
        else:
            texto = f'{self.firmware} · modo {self.modo}'
        self.estado.setText(texto)
        self.boton_grabar.setText('Detener grabación' if self.registro.activo else 'Grabar CSV')

    # --- Varios ---
    def _enviar_orden(self):
        orden = self.orden.text().strip()
        if orden:
            self.enviar(orden)
            self.orden.clear()

    def _grabar(self):
        if self.registro.activo:
            self.registro.detener()
            return
        if not self.campos:
            QMessageBox.information(self, 'Grabar', 'Conecta el ESP32 primero.')
            return
        ruta, _ = QFileDialog.getSaveFileName(self, 'Grabar telemetría', 'telemetria.csv',
                                              'CSV (*.csv)')
        if ruta:
            self.registro.iniciar(ruta, self.campos, self.parametros)

    def _mostrar(self, texto, tipo=None):
        color = COLORES.get(tipo)
        if color:
            self.consola.appendHtml(f'<span style="color:{color}">{_html(texto)}</span>')
        else:
            self.consola.appendPlainText(texto)

    def changeEvent(self, evento):
        # Si la ventana pierde el foco, se sueltan los botones de movimiento.
        if evento.type() == QEvent.ActivationChange and not self.isActiveWindow():
            self._soltar()
        super().changeEvent(evento)

    def closeEvent(self, evento):
        self.registro.detener()
        if self.conexion.abierta:
            self._desconectar('ventana cerrada')
        super().closeEvent(evento)


def _html(texto):
    return texto.replace('&', '&amp;').replace('<', '&lt;').replace('>', '&gt;')
