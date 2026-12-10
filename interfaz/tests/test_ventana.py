"""Prueba de humo: la ventana procesa líneas del firmware sin un ESP32 conectado."""

import os

os.environ.setdefault('QT_QPA_PLATFORM', 'offscreen')

import pytest
from PySide6.QtWidgets import QApplication

from interfaz.ventana import Ventana


@pytest.fixture(scope='module')
def ventana():
    app = QApplication.instance() or QApplication([])
    v = Ventana()
    yield v
    v.close()
    app.processEvents()


def test_procesa_lineas_del_firmware(ventana):
    for linea in ['ID BRAZO_2GDL 0.1.0',
                  'CAMPOS ms,cuentas,q1,pot_mV,home,cero,pwm,servo_us,modo',
                  'PAR pwm_max 80 [0, 100]',
                  'PAR servo_min 1400 [1000, 2000]',
                  'PAR servo_max 1600 [1000, 2000]',
                  'T,1000,10,5.75,1600,0,0,0.0,0,APAGADO',
                  'T,1050,12,6.90,1600,1,1,40.0,1500,MANUAL',
                  'EVENTO LIMITE la base llego a q1_min o q1_max',
                  'ERROR PWM: limite de la base']:
        ventana.recibir(linea)
    ventana.graficas.refrescar()
    assert ventana.firmware == 'BRAZO_2GDL 0.1.0'
    assert ventana.modo == 'MANUAL'
    assert ventana.manual.q1.text() == '6.90°'
    assert ventana.manual.pwm.maximum() == 80
    assert ventana.manual.pulso.minimum() == 1400
    assert ventana.ajustes.tabla.rowCount() == 3
    assert len(ventana.graficas.t) == 2
