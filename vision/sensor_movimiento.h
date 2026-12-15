#ifndef SENSOR_MOVIMIENTO_H
#define SENSOR_MOVIMIENTO_H

#include <cstdint>
#include <vector>

namespace Vision {

enum class Decision { Izquierda, Derecha, SinMovimiento, Abstencion };

const char* Nombre(Decision decision);

struct Evidencia {
    Decision decision = Decision::Abstencion;
    bool tienePar = false;
    float actividad = 0;
    float balance = 0;
    float desplazamiento = 0;
    float centroAparicion = -1;
    float centroDesaparicion = -1;
};

class SensorMovimiento {
public:
    void Reiniciar(int ancho, int alto);
    Evidencia Actualizar(const std::vector<std::uint8_t>& pixeles);

private:
    int ancho = 0;
    int alto = 0;
    bool tieneAnterior = false;
    std::vector<std::uint8_t> anterior;
};

}

#endif
