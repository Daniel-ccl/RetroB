#include "anillos.h"
#include "raymath.h"

#include <algorithm>
#include <cmath>

namespace Cueva {
namespace {
struct Sector {
    Vector2 direccion;
    float coseno;
    std::array<Vector2, 2> bordes;
};

Vector2 Radial(float angulo) { return {std::sin(angulo), std::cos(angulo)}; }
float Cruz(Vector2 a, Vector2 b) { return a.x * b.y - a.y * b.x; }

const auto Sectores = [] {
    std::array<Sector, Anillos.size()> sectores{};
    for (std::size_t i = 0; i < Anillos.size(); ++i) {
        const auto& a = Anillos[i];
        sectores[i] = {Radial(a.puerta), std::cos(a.abertura),
                       {Radial(a.puerta - a.abertura), Radial(a.puerta + a.abertura)}};
    }
    return sectores;
}();

bool Hueco(Vector2 p, const Sector& s, float radio, float margen = 0) {
    return Vector2DotProduct(p, s.direccion) > radio * s.coseno + margen;
}
}

Vector3 PolarAnillo(float radio, float angulo, float y) {
    const auto v = Radial(angulo);
    return {CentroAnillos.x + radio * v.x, y, CentroAnillos.z + radio * v.y};
}

const std::array<ReflejoAnillo, 4>& ReflejosAnillos() {
    static const std::array<ReflejoAnillo, 4> reflejos{{
        {PolarAnillo(8.8f, 0.98f), 8.45f, 20.0f},
        {PolarAnillo(6.95f, 0.38f), 6.45f, 8.9f},
        {PolarAnillo(6.3f, -0.52f), 5.6f, 8.1f},
        {PolarAnillo(4.62f, -1.38f), 4.3f, 7.9f}
    }};
    return reflejos;
}

bool ColisionAnillos(Vector3 posicion, float radio) {
    const Vector2 p{posicion.x - CentroAnillos.x, posicion.z - CentroAnillos.z};
    const float distancia = Vector2Length(p);
    for (std::size_t i = 0; i < Anillos.size(); ++i) {
        const auto& a = Anillos[i];
        if (distancia >= a.interior - radio && distancia <= a.exterior + radio &&
            !Hueco(p, Sectores[i], distancia, radio * 0.33f)) return true;
    }
    return false;
}

float DistanciaAnillos(Ray rayo) {
    const Vector2 origen{rayo.position.x - CentroAnillos.x, rayo.position.z - CentroAnillos.z};
    const Vector2 direccion{rayo.direction.x, rayo.direction.z};
    const float a = Vector2LengthSqr(direccion);
    if (a < 0.000001f) return 100;
    const float b = Vector2DotProduct(origen, direccion);
    const float c = Vector2LengthSqr(origen);
    float minima = 100;
    for (std::size_t i = 0; i < Anillos.size(); ++i) {
        const auto& anillo = Anillos[i];
        const auto& sector = Sectores[i];
        for (const float radio : {anillo.interior, anillo.exterior}) {
            const float disco = b * b - a * (c - radio * radio);
            if (disco < 0) continue;
            const float raiz = std::sqrt(disco);
            for (const float t : {(-b - raiz) / a, (-b + raiz) / a}) {
                if (t > 0 && t < minima &&
                    !Hueco(Vector2Add(origen, Vector2Scale(direccion, t)), sector, radio)) minima = t;
            }
        }
        for (const Vector2 lado : sector.bordes) {
            const float denominador = Cruz(direccion, lado);
            if (std::abs(denominador) < 0.00001f) continue;
            const float t = -Cruz(origen, lado) / denominador;
            if (t <= 0 || t >= minima) continue;
            const float r = Vector2DotProduct(Vector2Add(origen, Vector2Scale(direccion, t)), lado);
            if (r >= anillo.interior && r <= anillo.exterior) minima = t;
        }
    }
    return minima;
}

float Pulso(const Senuelo& senuelo, int paso) {
    const float corriente = senuelo.frecuencia * paso / 30.0f + senuelo.fase;
    return corriente - std::floor(corriente) < 0.55f ? 1.0f : 0.0f;
}
}
