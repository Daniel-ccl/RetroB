#pragma once

#include "raylib.h"
#include <array>

namespace Cueva {
inline constexpr Vector3 CentroAnillos{0, 3, -1};
inline constexpr Vector3 LuzAnillos{0, 3, -1};
struct Anillo {
    float interior, exterior, puerta, abertura;
};
inline constexpr std::array<Anillo, 2> Anillos{{
    {8.25f, 9.45f, 0.98f, 0.24f},
    {4.15f, 5.35f, -1.38f, 0.29f}
}};
struct Senuelo {
    Vector3 posicion;
    float frecuencia, fase;
};
inline constexpr std::array<Senuelo, 3> Senuelos{{
    {{-7.9f, 3.1f, 9.0f}, 1.15f, 0.6f},
    {{7.4f, 2.8f, -2.1f}, 0.85f, 0.1f},
    {{-5.8f, 3.4f, -4.1f}, 1.35f, 0.3f}
}};
struct ReflejoAnillo {
    Vector3 posicion;
    float minimo, maximo;
};
Vector3 PolarAnillo(float radio, float angulo, float y = 3.0f);
const std::array<ReflejoAnillo, 4>& ReflejosAnillos();
bool ColisionAnillos(Vector3 posicion, float radio);
float DistanciaAnillos(Ray rayo);
float Pulso(const Senuelo& senuelo, int paso);
}
