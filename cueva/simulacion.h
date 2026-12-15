#pragma once

#include "raylib.h"

#include <array>
#include <cstdint>
#include <random>
#include <vector>

namespace Cueva {

enum class Caverna { Laberinto, Anillos };

inline constexpr unsigned SemillaInicial = 31;
inline constexpr int Poblacion = 10;
inline constexpr int Generaciones = 60;
inline constexpr int Frecuencia = 30;
inline constexpr int Duracion = 26;
inline constexpr int Entradas = 8;
inline constexpr int Ocultas = 6;
inline constexpr int Salidas = 3;
inline constexpr Vector3 Luz{3.5f, 3.0f, -12.0f};

struct PasoCueva {
    BoundingBox muro;
    Vector3 reflejo;
};

inline constexpr std::array<PasoCueva, 3> Pasos{{
    {{{-12, 0, 5.8f}, {2.3f, 7, 7.2f}}, {4.7f, 3.2f, 6.5f}},
    {{{-2.3f, 0, -0.7f}, {12, 7, 0.7f}}, {-4.7f, 3.2f, 0}},
    {{{-12, 0, -7.2f}, {2.3f, 7, -5.8f}}, {4.7f, 3.2f, -6.5f}}
}};
inline constexpr int MetaPoblacion = 8;
inline constexpr int MetaRacha = 3;

struct Activaciones {
    std::array<float, Entradas> entrada{};
    std::array<float, Ocultas> oculta{};
    std::array<float, Salidas> salida{};
};

struct Red {
    std::array<std::array<float, Entradas + 1>, Ocultas> interna{};
    std::array<std::array<float, Ocultas + 1>, Salidas> externa{};
    Activaciones Evaluar(const std::array<float, Entradas>& entrada) const;
    std::array<float, Entradas> Gradiente(const Activaciones& a, int salida) const;
    void Cruzar(const Red& pareja, std::mt19937& azar);
    float Distancia(const Red& otra) const;
    void Variar(std::mt19937& azar, float amplitud, float probabilidad);
};

struct Estado {
    Vector3 posicion{};
    float rumbo = 0;
    float cabeceo = 0;
    Activaciones red{};
};

struct Herencia {
    float cruce = 0;
    float mutacion = 0;
};

struct Mosca {
    Red genoma;
    Estado estado;
    Herencia herencia;
    float mejorDistancia = 0;
    float distancia = 0;
    int choques = 0;
    int llegada = 0;

    float Puntuacion() const;
};

struct Resultado {
    float puntuacion = 0;
    int llegadas = 0;
};

class Simulacion {
public:
    explicit Simulacion(Caverna caverna = Caverna::Laberinto) : caverna(caverna) {}
    void Reiniciar(unsigned semilla);
    Caverna Escenario() const { return caverna; }
    Vector3 Meta() const;
    int DuracionRonda() const { return caverna == Caverna::Anillos ? 32 : Duracion; }
    void Paso();

    const auto& Moscas() const { return moscas; }
    const auto& Resultados() const { return resultados; }
    const auto& Grabacion() const { return grabacion; }
    const auto& Trayectoria(int indice) const { return trayectorias[indice]; }
    const Red& GenomaGrabado() const { return genomaGrabado; }
    Herencia HerenciaGrabada() const { return herenciaGrabada; }
    int Generacion() const { return generacion; }
    int PasoGeneracion() const { return paso; }
    int GrabadaEn() const { return grabadaEn; }
    int MejorLlegada() const { return mejorLlegada; }
    bool Terminada() const { return finalizada; }
    int Racha() const { return racha; }

private:
    void ColocarMoscas();
    void AvanzarGeneracion();

    Caverna caverna;
    std::mt19937 azar;
    std::array<Mosca, Poblacion> moscas{};
    std::array<Resultado, Generaciones> resultados{};
    std::array<std::vector<Estado>, Poblacion> trayectorias;
    std::vector<Estado> grabacion;
    Red genomaGrabado;
    Herencia herenciaGrabada;
    int paso = 0;
    int generacion = 1;
    int grabadaEn = 0;
    int mejorLlegada = 0;
    int racha = 0;
    bool finalizada = false;
    float mejorPuntuacion = -10000;
};

Vector3 Adelante(float rumbo, float cabeceo = 0);
bool Autoprueba(Caverna caverna = Caverna::Laberinto);
}
