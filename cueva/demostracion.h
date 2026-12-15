#pragma once

#include "simulacion.h"

namespace Cueva {

class Demostracion {
public:
    void Actualizar(float dt);
    void Dibujar(int ancho, int alto) const;

    explicit Demostracion(Caverna caverna = Caverna::Laberinto);

private:
    void Reiniciar();
    void Avanzar();
    void DibujarEscena(bool primeraPersona, const Estado& estado) const;
    void DibujarPanel(int ancho, int alto, const Activaciones& activaciones, const Red& genoma) const;

    Simulacion simulacion;
    unsigned semilla = SemillaInicial;
    int seleccion = 0;
    int fotograma = 0;
    int velocidad = 4;
    int pasosMeta = 0;
    int vistaPanel = 0;
    int sensor = 0;
    int salida = 0;
    float perturbacion = 0;
    float acumulado = 0;
    bool pausa = false;
    bool panel = false;
    bool pov = true;
};

}
