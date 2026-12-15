#include "sensor_movimiento.h"

#include <algorithm>
#include <cmath>

namespace Vision {

const char* Nombre(Decision decision) {
    switch (decision) {
        case Decision::Izquierda: return "izquierda";
        case Decision::Derecha: return "derecha";
        case Decision::SinMovimiento: return "sin_movimiento_visible";
        case Decision::Abstencion: return "abstencion";
    }
    return "abstencion";
}

void SensorMovimiento::Reiniciar(int nuevoAncho, int nuevoAlto) {
    ancho = std::max(0, nuevoAncho);
    alto = std::max(0, nuevoAlto);
    anterior.resize(static_cast<std::size_t>(ancho) * alto);
    tieneAnterior = false;
}

Evidencia SensorMovimiento::Actualizar(const std::vector<std::uint8_t>& pixeles) {
    Evidencia evidencia;
    if (pixeles.empty() || pixeles.size() != anterior.size()) {
        tieneAnterior = false;
        return evidencia;
    }
    if (!tieneAnterior) {
        anterior = pixeles;
        tieneAnterior = true;
        return evidencia;
    }

    int aparicion = 0, desaparicion = 0;
    std::int64_t momentoAparicion = 0, momentoDesaparicion = 0;
    for (int y = 0; y < alto; ++y) {
        const auto inicio = static_cast<std::size_t>(y) * ancho;
        for (int x = 0; x < ancho; ++x) {
            const auto i = inicio + x;
            const int delta = int(pixeles[i]) - int(anterior[i]);
            if (delta >= 6) {
                aparicion += delta;
                momentoAparicion += delta * std::int64_t(x);
            } else if (delta <= -6) {
                desaparicion -= delta;
                momentoDesaparicion -= delta * std::int64_t(x);
            }
        }
    }
    anterior = pixeles;

    evidencia.tienePar = true;
    const int total = aparicion + desaparicion;
    evidencia.actividad = float(total) / (255.0f * ancho * alto);
    if (total == 0) {
        evidencia.decision = Decision::SinMovimiento;
        return evidencia;
    }
    evidencia.balance = 2.0f * std::min(aparicion, desaparicion) / total;
    if (aparicion) evidencia.centroAparicion = float(momentoAparicion) / aparicion;
    if (desaparicion) evidencia.centroDesaparicion = float(momentoDesaparicion) / desaparicion;
    if (!aparicion || !desaparicion) return evidencia;

    evidencia.desplazamiento = evidencia.centroAparicion - evidencia.centroDesaparicion;
    if (std::min(aparicion, desaparicion) >= 48 && evidencia.balance >= 0.35f &&
        std::abs(evidencia.desplazamiento) >= 1.0f) {
        evidencia.decision = evidencia.desplazamiento < 0 ? Decision::Izquierda : Decision::Derecha;
    }
    return evidencia;
}

}
