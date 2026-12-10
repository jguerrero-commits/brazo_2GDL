from interfaz.protocolo import interpretar

CAMPOS = ['ms', 'cuentas', 'q1', 'pot_mV', 'home', 'cero', 'pwm', 'servo_us', 'modo']


def test_telemetria_por_nombre():
    m = interpretar('T,1200,313,180.00,1650,1,0,40.0,1500,MANUAL', CAMPOS)
    assert m.tipo == 'T'
    assert m.datos['cuentas'] == 313
    assert m.datos['q1'] == 180.0
    assert m.datos['modo'] == 'MANUAL'


def test_telemetria_sin_campos_no_se_interpreta():
    assert interpretar('T,1200,313', []).tipo == 'TEXTO'
    assert interpretar('T,1200,313', CAMPOS).tipo == 'TEXTO'   # columnas incompletas


def test_valor_no_numerico_queda_como_texto():
    m = interpretar('T,1,2,nan,4,0,0,0.0,0,APAGADO', CAMPOS)
    assert m.datos['q1'] != m.datos['q1']                     # nan


def test_campos_id_ok_error():
    assert interpretar('CAMPOS ms,q1', []).datos == ['ms', 'q1']
    assert interpretar('ID BRAZO_2GDL 0.1.0', []).datos == 'BRAZO_2GDL 0.1.0'
    assert interpretar('OK PWM', []).datos == 'PWM'
    m = interpretar('ERROR PWM: espera antes de invertir', [])
    assert m.tipo == 'ERROR' and 'invertir' in m.datos


def test_evento():
    m = interpretar('EVENTO ATASCO PWM alto sin movimiento', [])
    assert m.datos == ('ATASCO', 'PWM alto sin movimiento')


def test_datos_de_ensayo():
    assert interpretar('D,24,-15', []).datos == (24, -15)
    m = interpretar('FIN EXP 400', [])
    assert m.tipo == 'FIN' and m.datos == 'EXP 400'
    assert interpretar('D,roto', []).tipo == 'TEXTO'


def test_parametro():
    m = interpretar('PAR q1_min -180 [-360, 360]', [])
    assert m.datos == ('q1_min', -180.0, -360.0, 360.0)
    assert interpretar('PAR roto', []).tipo == 'TEXTO'
