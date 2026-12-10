import math

import numpy as np
import pytest

from interfaz.identificacion import (ajustar_escalon, ajustar_modelo, parametros_dinamicos,
                                     velocidad)

# Motor simulado: v = k_a·q̈ + k_v·q̇ + v_c·sign(q̇), con τ = k_a/k_v = 50 ms.
K_V, V_C, TAU = 1.2, 0.8, 0.05
CUENTAS_VUELTA = 626


def ensayo(v, duracion=0.8, cuantizar=False):
    """t [s] y q [rad] de un escalón de voltaje v desde el reposo (500 Hz)."""
    t = np.arange(0, duracion, 0.002)
    w_final = math.copysign(max(abs(v) - V_C, 0) / K_V, v)
    q = w_final * (t - TAU * (1 - np.exp(-t / TAU)))      # integral de la exponencial
    if cuantizar:
        paso = 2 * math.pi / CUENTAS_VUELTA
        q = np.round(q / paso) * paso
    return t, q


def resultados(niveles, cuantizar=False):
    lista = []
    for v in niveles:
        t, q = ensayo(v, cuantizar=cuantizar)
        ajuste = ajustar_escalon(t, velocidad(t, q))
        lista.append(None if ajuste is None else {'v': v, 'w_final': ajuste[0], 'tau': ajuste[1]})
    return lista


def test_velocidad_de_una_rampa():
    t = np.arange(0, 0.1, 0.002)
    assert velocidad(t, 3 * t)[10:-10] == pytest.approx(3)


def test_escalon_sin_movimiento_es_none():
    t, q = ensayo(0.5)              # por debajo de v_c: zona muerta
    assert ajustar_escalon(t, velocidad(t, q)) is None


def test_recupera_el_modelo():
    modelo = ajustar_modelo(resultados([3, -3, 4, -4, 6, -6, 0.5]))
    assert modelo['k_v'] == pytest.approx(K_V, rel=0.02)
    assert modelo['v_c'] == pytest.approx(V_C, abs=0.05)
    assert modelo['tau'] == pytest.approx(TAU, abs=0.006)
    assert modelo['k_a'] == pytest.approx(K_V * TAU, rel=0.15)


def test_recupera_el_modelo_con_la_resolucion_del_encoder():
    modelo = ajustar_modelo(resultados([4, -4, 6, -6, 8, -8], cuantizar=True))
    assert modelo['k_v'] == pytest.approx(K_V, rel=0.05)
    assert modelo['v_c'] == pytest.approx(V_C, abs=0.2)
    assert modelo['tau'] == pytest.approx(TAU, abs=0.015)


def test_un_solo_nivel_no_alcanza():
    assert ajustar_modelo(resultados([4, -4])) is None


def test_parametros_dinamicos():
    c, J_r = parametros_dinamicos(k_v=2.0, k_a=0.1, R=4.0, M11=0.01)
    assert c == pytest.approx(2.0)          # R/k_v
    assert J_r == pytest.approx(0.04)       # k_a/c − M11
