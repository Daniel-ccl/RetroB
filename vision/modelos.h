#ifndef VISION_MODELOS_H
#define VISION_MODELOS_H

#include "sensor_movimiento.h"

#include <array>
#include <iosfwd>

namespace Vision {

using Entradas = std::array<double, 3>;
constexpr int NodosOcultos = 8;

struct Salida {
    Decision decision = Decision::Abstencion;
    std::array<double, 4> valores{};
    std::array<double, NodosOcultos> oculta{};
    Entradas normalizadas{};
};

struct Reglas {
    Decision decision = Decision::Abstencion;
    Entradas pertenencias{};
    std::array<double, 4> fuerzas{};
};

using ParametrosDifusos = std::array<double, 7>;
constexpr ParametrosDifusos DifusoInicial{0.00015, 0.003, 0.25, 0.8, 0.01, 0.09, 0.55};

Entradas FormarEntradas(const Evidencia& evidencia, int ancho);
Reglas EvaluarDifuso(const Entradas& x, const ParametrosDifusos& p, bool tienePar);

class Modelos {
public:
    bool Cargar(const char* ruta);
    bool Disponible() const { return cargado; }
    Salida Inferir(const Entradas& x, bool red, bool tienePar) const;
    const ParametrosDifusos& Parametros() const { return parametros; }

private:
    bool cargado = false;
    Entradas media{}, escala{};
    std::array<Entradas, 4> lineal{};
    std::array<double, 4> sesgoLineal{};
    std::array<Entradas, NodosOcultos> primera{};
    std::array<double, NodosOcultos> sesgoPrimera{};
    std::array<std::array<double, NodosOcultos>, 4> segunda{};
    std::array<double, 4> sesgoSegunda{};
    ParametrosDifusos parametros = DifusoInicial;
};

bool VerificarParidad(const Modelos& modelos, const char* ruta, std::ostream& salida);

}

#endif
