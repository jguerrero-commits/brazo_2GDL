"""Prueba de humo: la ventana procesa líneas del firmware sin un ESP32 conectado."""

import os

os.environ.setdefault('QT_QPA_PLATFORM', 'offscreen')

import pytest
from PySide6.QtWidgets import QApplication

from interfaz.ventana import Ventana

CAMPOS = 'CAMPOS ms,cuentas,q1,q1_ref,w1,q2,q2_ref,pot_mV,home,cero,pwm,servo_us,mov,modo'
PARAMETROS = {'pwm_max': 80, 'servo_min': 1400, 'servo_max': 1600, 'q1_min': -90,
              'q1_max': 90, 'kp': 30, 'ki': 0, 'kd': 0.5,
              'cal_q_a': 0, 'cal_us_a': 1500, 'cal_mv_a': 1000,
              'cal_q_b': 90, 'cal_us_b': 1700, 'cal_mv_b': 2000}


@pytest.fixture(scope='module')
def ventana():
    app = QApplication.instance() or QApplication([])
    v = Ventana()
    yield v
    v.close()
    app.processEvents()


def test_procesa_lineas_del_firmware(ventana):
    lineas = ['ID BRAZO_2GDL 0.1.0', CAMPOS]
    lineas += [f'PAR {n} {v:g} [-1000, 3300]' for n, v in PARAMETROS.items()]
    lineas += ['T,1000,10,5.75,nan,0.0,nan,nan,1600,0,0,0.0,0,0,APAGADO',
               'T,1050,12,6.90,10.00,30.5,45.0,45.0,1500,1,1,40.0,1600,1,POSICION',
               'EVENTO HOME_OK cero fijado en el home',
               'ERROR POS: q1 fuera de q1_min..q1_max']
    for linea in lineas:
        ventana.recibir(linea)
    ventana.graficas.refrescar()

    assert ventana.firmware == 'BRAZO_2GDL 0.1.0'
    assert ventana.modo == 'POSICION'
    assert ventana.manual.q1.text() == '6.90°'
    assert ventana.manual.pwm.maximum() == 80
    assert ventana.control.etiquetas['error'].text() == '3.10°'
    assert ventana.control.q1.maximum() == 90
    assert ventana.control.mover_codo.isEnabled()          # el servo está calibrado
    assert (ventana.control.q2.minimum(), ventana.control.q2.maximum()) == (-45, 45)
    assert ventana.calibracion.valida.text() == 'válida'
    assert ventana.ajustes.tabla.rowCount() == len(PARAMETROS)
    assert len(ventana.graficas.t) == 2
    assert len(ventana.vista.puntos_rastro) == 1        # la primera muestra no tiene q2


def test_programa_avanza_con_los_mensajes(ventana):
    enviadas = []
    ventana.movimiento.enviar = lambda orden, mostrar=True: enviadas.append(orden)
    ventana.movimiento.editor.setPlainText('G0 A10\nG0 A20')
    ventana.movimiento._ejecutar()
    for linea in ['OK G0', 'EVENTO FIN_MOV movimiento terminado', 'OK G0']:
        ventana.recibir(linea)
    assert enviadas == ['G0 A10', 'G0 A20']
    ventana.paro()                                       # PARO cancela el programa
    assert ventana.movimiento.programa is None


def test_mandos_manuales_desactivados_en_posicion(ventana):
    ventana._vigilar()
    assert not ventana.manual.boton_mas.isEnabled()       # sin telemetría reciente
    ventana.manual.habilitar(True, 'POSICION')
    assert not ventana.manual.boton_mas.isEnabled()
    ventana.manual.habilitar(True, 'APAGADO')
    assert ventana.manual.boton_mas.isEnabled()
