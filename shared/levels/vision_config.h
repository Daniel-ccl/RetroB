#ifndef VISION_CONFIG_H
#define VISION_CONFIG_H

#include <cmath>

namespace Vision {

struct Configuracion {
    int ancho = 96;
    int alto = 54;
    int pasoMuestreo = 5;
    int contraste = 164;
    int semilla = 1;
    float velocidad = 12.0f;
    float posicionInicial = 0.0f;
    bool oclusion = false;
};

inline bool Valida(const Configuracion& cfg) {
    return cfg.ancho >= 32 && cfg.ancho <= 256 && cfg.alto >= 24 && cfg.alto <= 144 &&
           cfg.pasoMuestreo >= 2 && cfg.pasoMuestreo <= 15 && cfg.semilla >= 0 && cfg.semilla < 1000000 &&
           cfg.contraste >= 8 && cfg.contraste <= 227 && cfg.velocidad >= 4 && cfg.velocidad <= 36 &&
           std::abs(cfg.posicionInicial) <= 5;
}

}

#endif
