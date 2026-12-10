"""Interfaz común de los paneles de mando. La ventana llama a estos métodos;
cada panel redefine solo los que necesita."""

from PySide6.QtWidgets import QWidget


class PanelMando(QWidget):
    def actualizar(self, estado):
        """Nueva muestra de telemetría (dict por nombre de campo)."""

    def actualizar_parametros(self, parametros):
        """Llegó un parámetro; 'parametros' tiene todos los recibidos hasta ahora."""

    def mensaje(self, mensaje):
        """Mensaje del firmware que no es telemetría (OK, ERROR, EVENTO, ...)."""

    def habilitar(self, listo, modo):
        """listo: conectado y con telemetría reciente; modo: modo del firmware."""

    def detener(self, avisar=True):
        """Soltar los botones mantenidos. avisar=False: la ventana enviará PARO."""

    def cancelar(self):
        """PARO o conexión perdida: abandonar cualquier secuencia en curso."""
