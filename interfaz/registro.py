"""Grabación de la telemetría en un archivo CSV.

Junto al CSV se guardan los parámetros del firmware en un JSON con el mismo
nombre (los usa simulacion/simular_base.m).
"""

import csv
import json
from pathlib import Path


class Registro:
    def __init__(self):
        self._archivo = None
        self._escritor = None
        self._campos = []

    @property
    def activo(self):
        return self._archivo is not None

    def iniciar(self, ruta, campos, parametros=None):
        self.detener()
        if parametros is not None:
            Path(ruta).with_suffix('.json').write_text(json.dumps(parametros, indent=2),
                                                       encoding='utf-8')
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
