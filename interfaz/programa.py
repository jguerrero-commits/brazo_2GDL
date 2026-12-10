"""Ejecución de un programa de código G, línea por línea.

Se envía una línea y se espera su OK. Si la línea mueve el brazo, se espera
además el evento que indica que terminó (FIN_MOV, o HOME_OK para G28). Un
ERROR o un evento de falla detienen el programa.
"""

import re

FALLAS = {'ATASCO', 'ENCODER', 'HOME_TIEMPO', 'SENTIDO', 'TRAYECTORIA', 'LIMITE'}


def limpiar(texto):
    """Líneas sin comentarios (';' hasta el final, o entre paréntesis) ni vacías."""
    lineas = []
    for linea in texto.splitlines():
        linea = re.sub(r'\(.*?\)', '', linea).split(';')[0].strip()
        if linea:
            lineas.append(linea)
    return lineas


def evento_final(linea):
    """Evento que marca el final de la línea, o None si no mueve el brazo."""
    palabras = linea.upper().split()
    if palabras[0] == 'G28':
        return 'HOME_OK'
    if palabras[0] in ('G0', 'G00', 'G1', 'G01') and any(p[0] in 'ABXY' for p in palabras[1:]):
        return 'FIN_MOV'
    return None


class Programa:
    def __init__(self, texto):
        self.lineas = limpiar(texto)
        self.indice = -1
        self.espera = None     # 'OK', el código de evento esperado o None
        self.error = None

    @property
    def terminado(self):
        return self.error is not None or self.indice >= len(self.lineas)

    def siguiente(self):
        """Avanza a la siguiente línea y la devuelve; None si ya no hay."""
        self.indice += 1
        if self.terminado:
            self.espera = None
            return None
        self.espera = 'OK'
        return self.lineas[self.indice]

    def recibir(self, mensaje):
        """Procesa un mensaje del firmware. True si ya se puede enviar la siguiente línea."""
        if self.espera is None:
            return False
        if mensaje.tipo == 'ERROR':
            return self._fallar(mensaje.datos)
        if mensaje.tipo == 'EVENTO' and mensaje.datos[0] in FALLAS:
            return self._fallar(f'{mensaje.datos[0]} {mensaje.datos[1]}')
        linea = self.lineas[self.indice]
        if self.espera == 'OK' and mensaje.tipo == 'OK' and mensaje.datos == linea.split()[0].upper():
            self.espera = evento_final(linea)
            return self.espera is None
        if mensaje.tipo == 'EVENTO' and mensaje.datos[0] == self.espera:
            self.espera = None
            return True
        return False

    def _fallar(self, motivo):
        self.error = f'línea {self.indice + 1} ({self.lineas[self.indice]}): {motivo}'
        self.espera = None
        return False
