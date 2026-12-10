"""Cálculos del brazo que necesita la interfaz (sin Qt, se prueban con pytest).

Los criterios son los mismos que en el firmware (firmware/lib/calculo).
"""

CALIBRACION = ('cal_q_a', 'cal_us_a', 'cal_mv_a', 'cal_q_b', 'cal_us_b', 'cal_mv_b')


def calibracion_valida(p):
    if not all(clave in p for clave in CALIBRACION):
        return False
    return (abs(p['cal_q_b'] - p['cal_q_a']) >= 5 and abs(p['cal_us_b'] - p['cal_us_a']) >= 10
            and abs(p['cal_mv_b'] - p['cal_mv_a']) >= 20)


def angulo_de_pulso(p, us):
    """Ángulo del codo al que lleva un pulso, según la calibración."""
    return p['cal_q_a'] + (us - p['cal_us_a']) * (p['cal_q_b'] - p['cal_q_a']) / (
        p['cal_us_b'] - p['cal_us_a'])


def rango_q2(p):
    """Ángulos del codo alcanzables dentro de servo_min..servo_max; None sin calibrar."""
    if not calibracion_valida(p) or 'servo_min' not in p or 'servo_max' not in p:
        return None
    a, b = angulo_de_pulso(p, p['servo_min']), angulo_de_pulso(p, p['servo_max'])
    return min(a, b), max(a, b)
