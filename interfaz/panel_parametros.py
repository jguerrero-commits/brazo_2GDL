"""Tabla de parámetros del firmware: leer (PAR), cambiar y guardar en la flash."""

from PySide6.QtCore import Qt
from PySide6.QtGui import QColor
from PySide6.QtWidgets import (QHBoxLayout, QHeaderView, QMessageBox, QPushButton,
                               QTableWidget, QTableWidgetItem, QVBoxLayout, QWidget)

EDITADO = QColor('#fff3c4')


class PanelParametros(QWidget):
    def __init__(self, enviar):
        super().__init__()
        self.enviar = enviar
        self.filas = {}          # nombre -> fila
        self.editados = set()

        self.tabla = QTableWidget(0, 4)
        self.tabla.setHorizontalHeaderLabels(['Parámetro', 'Valor', 'Mínimo', 'Máximo'])
        self.tabla.horizontalHeader().setSectionResizeMode(QHeaderView.Stretch)
        self.tabla.verticalHeader().hide()
        self.tabla.itemChanged.connect(self._editado)

        self.boton_leer = QPushButton('Leer')
        self.boton_aplicar = QPushButton('Aplicar cambios')
        self.boton_guardar = QPushButton('Guardar en la flash')
        self.boton_leer.clicked.connect(lambda: self.enviar('PAR'))
        self.boton_aplicar.clicked.connect(self._aplicar)
        self.boton_guardar.clicked.connect(lambda: self.enviar('GUARDAR'))
        botones = QHBoxLayout()
        for boton in (self.boton_leer, self.boton_aplicar, self.boton_guardar):
            botones.addWidget(boton)

        capa = QVBoxLayout(self)
        capa.addWidget(self.tabla)
        capa.addLayout(botones)
        self.habilitar(False)

    def habilitar(self, si):
        for boton in (self.boton_leer, self.boton_aplicar, self.boton_guardar):
            boton.setEnabled(si)

    def actualizar_parametro(self, nombre, valor, minimo, maximo):
        self.tabla.blockSignals(True)
        if nombre not in self.filas:
            self.filas[nombre] = self.tabla.rowCount()
            self.tabla.insertRow(self.filas[nombre])
        fila = self.filas[nombre]
        for columna, texto in enumerate((nombre, f'{valor:g}', f'{minimo:g}', f'{maximo:g}')):
            celda = QTableWidgetItem(texto)
            if columna != 1:
                celda.setFlags(celda.flags() & ~Qt.ItemIsEditable)
            self.tabla.setItem(fila, columna, celda)
        self.editados.discard(nombre)
        self.tabla.blockSignals(False)

    def _editado(self, celda):
        if celda.column() == 1:
            nombre = self.tabla.item(celda.row(), 0).text()
            self.editados.add(nombre)
            celda.setBackground(EDITADO)

    def _aplicar(self):
        invalidos = []
        for nombre in sorted(self.editados):
            texto = self.tabla.item(self.filas[nombre], 1).text().replace(',', '.')
            try:
                valor = float(texto)
            except ValueError:
                invalidos.append(nombre)
                continue
            self.enviar(f'PAR {nombre} {valor:g}')
        if invalidos:
            QMessageBox.warning(self, 'Parámetros', 'No son números: ' + ', '.join(invalidos))
        self.enviar('PAR')       # vuelve a leer: muestra lo que el firmware aceptó
