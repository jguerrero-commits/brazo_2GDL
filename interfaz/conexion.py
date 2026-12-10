"""Puerto serie con el ESP32: lee líneas en un hilo y las entrega como señal de Qt."""

import threading

import serial
from serial.tools import list_ports
from PySide6.QtCore import QObject, Signal

VELOCIDAD = 115200


def puertos():
    return [p.device for p in sorted(list_ports.comports())]


class Conexion(QObject):
    linea = Signal(str)     # cada línea recibida, sin el fin de línea
    perdida = Signal(str)   # el puerto falló; el texto es el motivo

    def __init__(self):
        super().__init__()
        self._serie = None

    @property
    def abierta(self):
        return self._serie is not None

    def abrir(self, puerto):
        self._serie = serial.Serial(puerto, VELOCIDAD, timeout=0.1, write_timeout=0.2)
        threading.Thread(target=self._leer, args=(self._serie,), daemon=True).start()

    def cerrar(self):
        serie, self._serie = self._serie, None
        if serie is not None:
            try:
                serie.close()
            except (serial.SerialException, OSError):
                pass

    def enviar(self, orden):
        if self._serie is None:
            return False
        try:
            self._serie.write((orden + '\n').encode('ascii', errors='replace'))
            return True
        except (serial.SerialException, OSError) as error:
            self.perdida.emit(str(error))
            return False

    def _leer(self, serie):
        # Termina cuando se cierra el puerto o cuando falla la lectura.
        while self._serie is serie:
            try:
                datos = serie.readline()
            except (serial.SerialException, OSError, TypeError) as error:
                if self._serie is serie:
                    self.perdida.emit(str(error))
                return
            if datos:
                self.linea.emit(datos.decode('utf-8', errors='replace').strip())
