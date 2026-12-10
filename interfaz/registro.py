"""Grabación de la telemetría en un archivo CSV."""

import csv


class Registro:
    def __init__(self):
        self._archivo = None
        self._escritor = None
        self._campos = []

    @property
    def activo(self):
        return self._archivo is not None

    def iniciar(self, ruta, campos):
        self.detener()
        self._archivo = open(ruta, 'w', newline='', encoding='utf-8')
        self._escritor = csv.writer(self._archivo)
        self._campos = list(campos)
        self._escritor.writerow(self._campos)

    def agregar(self, muestra):
        if self._escritor is not None:
            self._escritor.writerow([muestra.get(c, '') for c in self._campos])

    def detener(self):
        if self._archivo is not None:
            self._archivo.close()
        self._archivo = self._escritor = None
