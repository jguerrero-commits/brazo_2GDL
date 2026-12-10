"""Identificación del motor de la base con ensayos de escalón (orden EXP).

Modelo efectivo de primer orden, en voltios:

    v = k_a·q̈ + k_v·q̇ + v_c·sign(q̇)

Con v constante desde el reposo, q̇ sube como una exponencial con constante de
tiempo τ = k_a/k_v hasta q̇_final = (v − v_c)/k_v. Con varios niveles de v se
ajusta la recta |v| = k_v·|q̇_final| + v_c, y k_a = k_v·τ.
"""

import numpy as np

MEDIA_VENTANA = 5        # la velocidad se deriva sobre 2·5 muestras (20 ms a 500 Hz)
FRACCION_FINAL = 0.3     # parte final del ensayo que se promedia para q̇_final
W_MIN = 0.05             # [rad/s] por debajo, el motor no se movió (zona muerta)


def velocidad(t, q):
    """q̇ por diferencias centradas en 2·MEDIA_VENTANA muestras. t [s], q [rad]."""
    t, q = np.asarray(t, float), np.asarray(q, float)
    h = MEDIA_VENTANA
    w = np.zeros(len(q))
    if len(q) > 2 * h:
        w[h:-h] = (q[2 * h:] - q[:-2 * h]) / (t[2 * h:] - t[:-2 * h])
        w[-h:] = w[-h - 1]
    return w


def ajustar_escalon(t, w):
    """(q̇_final, τ) de un ensayo, o None si el motor no se movió."""
    t, w = np.asarray(t, float), np.asarray(w, float)
    w_final = float(np.mean(w[int(len(w) * (1 - FRACCION_FINAL)):]))
    if abs(w_final) < W_MIN:
        return None
    objetivo = 0.632 * abs(w_final)              # 1 − e⁻¹ del valor final
    k = int(np.argmax(np.abs(w) >= objetivo))
    if k == 0:
        return w_final, float(t[0])
    w0, w1 = abs(w[k - 1]), abs(w[k])            # interpolación entre muestras
    tau = t[k - 1] + (objetivo - w0) * (t[k] - t[k - 1]) / (w1 - w0)
    return w_final, float(tau)


def ajustar_modelo(ensayos):
    """k_v, v_c, k_a y τ a partir de los ensayos con movimiento.

    ensayos: lista de dict con 'v' [V], 'w_final' [rad/s] y 'tau' [s]; los
    ensayos sin movimiento van como None. Devuelve None si hacen falta más
    niveles de voltaje distintos.
    """
    validos = [e for e in ensayos if e is not None]
    if len({round(abs(e['v']), 3) for e in validos}) < 2:
        return None
    v = np.array([abs(e['v']) for e in validos])
    w = np.array([abs(e['w_final']) for e in validos])
    k_v, v_c = np.polyfit(w, v, 1)
    if k_v <= 0:
        return None
    tau = float(np.mean([e['tau'] for e in validos]))
    return {'k_v': float(k_v), 'v_c': float(max(v_c, 0)), 'k_a': float(k_v * tau), 'tau': tau}


def parametros_dinamicos(k_v, k_a, R, M11):
    """Parámetros para la dinámica inversa (modo ff = 2).

    c = R/k_v [V/(N·m)]: voltios por N·m en la base. Supone K_t = K_b (en SI)
    y fricción viscosa pequeña, de modo que k_v ≈ K_b·N.
    J_r = k_a/c − M11 [kg·m²]: la inercia medida menos la del brazo con el
    codo como estaba en los ensayos.
    """
    c = R / k_v
    return c, k_a / c - M11
