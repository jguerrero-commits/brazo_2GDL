from interfaz.programa import Programa, evento_final, limpiar
from interfaz.protocolo import interpretar


def m(linea):
    return interpretar(linea, [])


def test_limpiar_quita_comentarios_y_vacias():
    texto = '; titulo\nG28\n\nG1 X10 (comentario) Y5 ; fin\n'
    assert limpiar(texto) == ['G28', 'G1 X10  Y5']


def test_evento_final():
    assert evento_final('G28') == 'HOME_OK'
    assert evento_final('g1 x10') == 'FIN_MOV'
    assert evento_final('G0 A30') == 'FIN_MOV'
    assert evento_final('G1 F600') is None       # solo cambia el avance
    assert evento_final('PAR kp 40') is None


def test_espera_ok_y_fin_de_movimiento():
    p = Programa('G28\nG1 F600\nG1 X10 Y5')
    assert p.siguiente() == 'G28'
    assert not p.recibir(m('OK G28'))            # falta HOME_OK
    assert not p.recibir(m('OK PAR'))            # otro mensaje: se ignora
    assert p.recibir(m('EVENTO HOME_OK cero fijado'))
    assert p.siguiente() == 'G1 F600'
    assert p.recibir(m('OK G1'))                 # no mueve: basta el OK
    assert p.siguiente() == 'G1 X10 Y5'
    assert not p.recibir(m('OK G1'))
    assert p.recibir(m('EVENTO FIN_MOV movimiento terminado'))
    assert p.siguiente() is None
    assert p.terminado and p.error is None


def test_error_detiene_el_programa():
    p = Programa('G1 X500 Y0\nG1 X10 Y0')
    p.siguiente()
    assert not p.recibir(m('ERROR G1: punto fuera del alcance del brazo'))
    assert p.terminado
    assert 'línea 1' in p.error and 'alcance' in p.error


def test_falla_durante_el_movimiento():
    p = Programa('G0 A30')
    p.siguiente()
    p.recibir(m('OK G0'))
    assert not p.recibir(m('EVENTO ATASCO PWM alto sin movimiento'))
    assert 'ATASCO' in p.error
