import pytest

from interfaz.modelo import calibracion_valida, directa, rango_q2, zona_alcanzable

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


def test_directa():
    p = {'L1': 0.08, 'L2': 0.08}
    codo, efector = directa(p, 0, 0)
    assert codo == pytest.approx((80, 0)) and efector == pytest.approx((160, 0))
    _, efector = directa(p, 90, -90)
    assert efector == pytest.approx((80, 80))


def test_zona_alcanzable():
    p = {**CALIBRADO, 'L1': 0.08, 'L2': 0.08, 'q1_min': -90, 'q1_max': 90}
    puntos = zona_alcanzable(p, n1=4, n2=2)
    assert len(puntos) == 15
    assert all(x * x + y * y <= 160.0 ** 2 + 1e-6 for x, y in puntos)
    assert zona_alcanzable({'L1': 0.08}) == []          # sin calibrar
