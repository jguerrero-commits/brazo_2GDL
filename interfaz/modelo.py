"""Cálculos del brazo que necesita la interfaz (sin Qt, se prueban con pytest).

Los criterios son los mismos que en el firmware (firmware/lib/calculo).
"""

import math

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


def directa(p, q1, q2):
    """Posiciones del codo y del efector [mm] para q1, q2 en grados."""
    L1, L2 = 1000 * p.get('L1', 0.08), 1000 * p.get('L2', 0.08)
    a, b = math.radians(q1), math.radians(q1 + q2)
    codo = (L1 * math.cos(a), L1 * math.sin(a))
    return codo, (codo[0] + L2 * math.cos(b), codo[1] + L2 * math.sin(b))


def inercia_base(p, q2):
    """M11 de la práctica 10 con barras uniformes [kg·m²], q2 en grados (igual que dinamica.cpp)."""
    m1, m2, L1, L2 = p['m1'], p['m2'], p['L1'], p['L2']
    lc1, lc2 = L1 / 2, L2 / 2
    I1, I2 = m1 * L1 ** 2 / 12, m2 * L2 ** 2 / 12
    alfa = I1 + I2 + m1 * lc1 ** 2 + m2 * (L1 ** 2 + lc2 ** 2)
    beta = m2 * L1 * lc2
    return alfa + 2 * beta * math.cos(math.radians(q2))


def zona_alcanzable(p, n1=40, n2=15):
    """Puntos del efector [mm] dentro de los límites de q1 y del servo (vacío sin calibrar)."""
    rango = rango_q2(p)
    if rango is None or 'q1_min' not in p or 'q1_max' not in p:
        return []
    puntos = []
    for i in range(n1 + 1):
        q1 = p['q1_min'] + (p['q1_max'] - p['q1_min']) * i / n1
        for j in range(n2 + 1):
            q2 = rango[0] + (rango[1] - rango[0]) * j / n2
            puntos.append(directa(p, q1, q2)[1])
    return puntos
