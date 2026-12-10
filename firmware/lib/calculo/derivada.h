// derivada.h: velocidad por diferencia en una ventana de N muestras.
// Con un encoder de poca resolución, una ventana más larga da menos ruido a
// cambio de más retraso (N·dt/2).
#pragma once

template <int N>
struct DerivadaVentana {
  float muestras[N] = {};
  int indice = 0;
  bool llena = false;

  void reiniciar(float x) {
    for (float& m : muestras) m = x;
    indice = 0;
    llena = true;
  }

  // x: valor actual, dt: periodo de muestreo. Devuelve dx/dt.
  float actualizar(float x, float dt) {
    if (!llena) reiniciar(x);
    const float anterior = muestras[indice];  // valor de hace N muestras
    muestras[indice] = x;
    indice = (indice + 1) % N;
    return (x - anterior) / (N * dt);
  }
};
