import pytest

from interfaz.modelo import calibracion_valida, rango_q2

CALIBRADO = {'cal_q_a': 0, 'cal_us_a': 1500, 'cal_mv_a': 1000,
             'cal_q_b': 90, 'cal_us_b': 1700, 'cal_mv_b': 2000,
             'servo_min': 1400, 'servo_max': 1600}


def test_calibracion_valida():
    assert calibracion_valida(CALIBRADO)
    assert not calibracion_valida({**CALIBRADO, 'cal_q_b': 2})       # ángulos casi iguales
    assert not calibracion_valida({'cal_q_a': 0})                    # faltan datos


def test_rango_q2():
    assert rango_q2(CALIBRADO) == pytest.approx((-45, 45))
    # Si el servo gira al revés (más pulso, menos ángulo), el intervalo sigue ordenado.
    invertido = {**CALIBRADO, 'cal_q_b': -90}
    assert rango_q2(invertido) == pytest.approx((-45, 45))
    assert rango_q2({**CALIBRADO, 'cal_mv_b': 1000}) is None
