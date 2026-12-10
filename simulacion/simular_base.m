function simular_base(archivo)
% simular_base.m: compara el movimiento medido de la base con el modelo identificado.
%
% 1. En la interfaz, pulsa "Grabar CSV", haz uno o varios movimientos (G0, G1)
%    y detén la grabación. Junto al CSV queda un JSON con los parámetros.
% 2. En MATLAB:  simular_base('telemetria.csv')
%
% La simulación reproduce el lazo del firmware a 500 Hz: el mismo PID con
% anti-windup y la misma prealimentación (parámetros kp, ki, kd, ff, k_v, k_a,
% v_c, c_par, J_r). La planta es el modelo identificado de la base:
%
%     a·q̈ + k_v·q̇ + v_c·sign(q̇) = v,  con a = k_a, o a = c·(J_r + M11(q2))
%                                        si ya se calcularon c y J_r.
%
% Si el modelo es bueno, q1 simulado y medido casi coinciden. Simplificaciones:
% la velocidad del PID es la real (sin la ventana de 20 ms del encoder) y las
% referencias se reconstruyen desde la telemetría (20 Hz).

datos = readtable(archivo, 'TextType', 'string');
p = jsondecode(fileread(regexprep(archivo, '\.csv$', '.json')));
datos = datos(datos.modo == "POSICION", :);
if height(datos) < 3
    error('El archivo no tiene muestras en modo POSICION.');
end
if p.k_a <= 0 && ~(p.c_par > 0 && p.J_r > 0)
    error('Faltan k_a o c_par y J_r: identifica primero el motor.');
end

% --- Referencias medidas (20 Hz) y reconstruidas a 500 Hz ---
t = (datos.ms - datos.ms(1)) / 1000;
q1_ref = deg2rad(datos.q1_ref);
q2_ref = deg2rad(datos.q2_ref);
sin_codo = isnan(q2_ref);
q2_ref(sin_codo) = deg2rad(datos.q2(sin_codo));   % codo sin mando: el medido
q2_ref(isnan(q2_ref)) = 0;                        % sin calibrar
dt = 0.002;
tk = (0:dt:t(end))';
% pchip: suave y sin sobrepasos, para poder derivar velocidad y aceleración.
q1 = interp1(t, q1_ref, tk, 'pchip');
q2 = interp1(t, q2_ref, tk, 'pchip');
w1 = gradient(q1, dt);  a1 = gradient(w1, dt);
w2 = gradient(q2, dt);  a2 = gradient(w2, dt);

% --- Lazo cerrado a 500 Hz con la planta integrada en pasos de 0.2 ms ---
v_max = p.v_fuente * p.pwm_max / 100;
subpasos = 10;
q = deg2rad(datos.q1(1));  w = 0;  integral = 0;
q_sim = zeros(size(tk));  v_sim = zeros(size(tk));
for k = 1:numel(tk)
    r = struct('q1', q1(k), 'w1', w1(k), 'a1', a1(k), 'q2', q2(k), 'w2', w2(k), 'a2', a2(k));
    e = r.q1 - q;
    sin_integral = prealimentacion(p, r) + p.kp * e + p.kd * (r.w1 - w);
    u = sin_integral + integral;
    if abs(u) < v_max || sign(u) ~= sign(e)          % anti-windup, como pid.h
        integral = integral + p.ki * e * dt;
    end
    integral = min(max(integral, -v_max), v_max);
    v = min(max(sin_integral + integral, -v_max), v_max);

    a = inercia(p, r.q2);
    for j = 1:subpasos
        w = w + (v - p.k_v * w - p.v_c * tanh(w / 0.05)) / a * (dt / subpasos);
        q = q + w * (dt / subpasos);
    end
    q_sim(k) = q;
    v_sim(k) = v;
end

% --- Comparación en los instantes de la telemetría ---
q_sim_t = rad2deg(interp1(tk, q_sim, t));
error_medido = datos.q1_ref - datos.q1;
error_simulado = datos.q1_ref - q_sim_t;
diferencia = datos.q1 - q_sim_t;
fprintf('diferencia medido - simulado: RMS %.2f°, máxima %.2f°\n', ...
        rms(diferencia), max(abs(diferencia)));
fprintf('error de seguimiento medido:   RMS %.2f°\n', rms(error_medido));
fprintf('error de seguimiento simulado: RMS %.2f°\n', rms(error_simulado));

figure('Name', 'Base: medido contra simulado');
subplot(3, 1, 1);
plot(t, datos.q1_ref, 'k--', t, datos.q1, t, q_sim_t);
grid on; ylabel('q1 [°]'); legend('referencia', 'medido', 'simulado');
title(sprintf('ff = %d', p.ff));
subplot(3, 1, 2);
plot(t, error_medido, t, error_simulado);
grid on; ylabel('error [°]'); legend('medido', 'simulado');
subplot(3, 1, 3);
plot(t, datos.pwm, tk, 100 * v_sim / p.v_fuente);
grid on; ylabel('PWM [%]'); xlabel('t [s]'); legend('medido', 'simulado');
end

function v = prealimentacion(p, r)
% Igual que Prealimentacion::voltaje (firmware/lib/calculo/dinamica.cpp).
if p.ff == 0
    v = 0;
    return
end
s = sign(r.w1) * (abs(r.w1) > 1e-3);
friccion = p.k_v * r.w1 + p.v_c * s;
if p.ff == 1
    v = friccion + p.k_a * r.a1;
else
    [M11, M12, h] = brazo(p, r.q2);
    tau = M11 * r.a1 + M12 * r.a2 - h * (2 * r.w1 * r.w2 + r.w2^2);
    v = friccion + p.c_par * (p.J_r * r.a1 + tau);
end
end

function a = inercia(p, q2)
% Inercia efectiva de la planta en voltios por rad/s².
if p.c_par > 0 && p.J_r > 0
    a = p.c_par * (p.J_r + brazo(p, q2));
else
    a = p.k_a;
end
end

function [M11, M12, h] = brazo(p, q2)
% Modelo de la práctica 10 con eslabones como barras uniformes.
lc1 = p.L1 / 2;  lc2 = p.L2 / 2;
I1 = p.m1 * p.L1^2 / 12;  I2 = p.m2 * p.L2^2 / 12;
alfa = I1 + I2 + p.m1 * lc1^2 + p.m2 * (p.L1^2 + lc2^2);
beta = p.m2 * p.L1 * lc2;
delta = I2 + p.m2 * lc2^2;
M11 = alfa + 2 * beta * cos(q2);
M12 = delta + beta * cos(q2);
h = beta * sin(q2);
end
