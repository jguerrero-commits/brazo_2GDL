"""Interpretación de las líneas que envía el firmware (ver docs/protocolo.md)."""

from dataclasses import dataclass


@dataclass
class Mensaje:
    tipo: str        # T, CAMPOS, ID, OK, ERROR, EVENTO, PAR, D, FIN o TEXTO
    linea: str       # línea original
    datos: object = None


def _valor(texto):
    """Convierte a int o float si se puede; si no, deja el texto."""
    for tipo in (int, float):
        try:
            return tipo(texto)
        except ValueError:
            pass
    return texto


def _parametro(resto):
    """'q1_min -180 [-360, 360]' -> ('q1_min', -180.0, -360.0, 360.0)"""
    nombre, valor, intervalo = resto.split(' ', 2)
    minimo, maximo = intervalo.strip('[]').split(',')
    return nombre, float(valor), float(minimo), float(maximo)


def interpretar(linea, campos):
    """Clasifica una línea. campos: nombres de las columnas de T (orden CAMPOS)."""
    linea = linea.strip()
    if linea.startswith('T,'):
        valores = linea.split(',')[1:]
        if campos and len(valores) == len(campos):
            return Mensaje('T', linea, dict(zip(campos, map(_valor, valores))))
        return Mensaje('TEXTO', linea)
    if linea.startswith('D,'):           # muestra de un ensayo: D,t_ms,cuentas
        try:
            t, cuentas = linea[2:].split(',')
            return Mensaje('D', linea, (int(t), int(cuentas)))
        except ValueError:
            return Mensaje('TEXTO', linea)

    clave, _, resto = linea.partition(' ')
    if clave == 'FIN':                   # FIN EXP n
        return Mensaje('FIN', linea, resto)
    if clave == 'CAMPOS':
        return Mensaje('CAMPOS', linea, resto.split(','))
    if clave in ('ID', 'OK', 'ERROR'):
        return Mensaje(clave, linea, resto)
    if clave == 'EVENTO':
        codigo, _, descripcion = resto.partition(' ')
        return Mensaje('EVENTO', linea, (codigo, descripcion))
    if clave == 'PAR':
        try:
            return Mensaje('PAR', linea, _parametro(resto))
        except ValueError:
            pass
    return Mensaje('TEXTO', linea)
