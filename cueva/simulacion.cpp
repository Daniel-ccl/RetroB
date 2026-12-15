#include "simulacion.h"
#include "anillos.h"

#include "raymath.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numeric>

namespace Cueva {
namespace {

constexpr float Dt = 1.0f / Frecuencia;
constexpr float Radio = 0.18f;
constexpr float RadioMeta = 0.90f;
constexpr BoundingBox Sala{{-12, 0.0f, -15}, {12, 7, 15}};
constexpr auto Esquinas = [] {
    std::array<Vector3, Pasos.size() * 2> puntos{};
    for (std::size_t i = 0; i < Pasos.size(); ++i) {
        const auto& muro = Pasos[i].muro;
        const float x = Pasos[i].reflejo.x > 0 ? muro.max.x + 0.45f : muro.min.x - 0.45f;
        puntos[2 * i] = {x, 3.0f, muro.max.z + 0.45f};
        puntos[2 * i + 1] = {x, 3.0f, muro.min.z - 0.45f};
    }
    return puntos;
}();

bool CercaMuro(Vector3 pos, Caverna cave) {
    if (cave == Caverna::Anillos) return ColisionAnillos(pos, Radio);
    return std::any_of(Pasos.begin(), Pasos.end(), [&](const auto& paso) {
        const auto& muro = paso.muro;
        return pos.x > muro.min.x - Radio && pos.x < muro.max.x + Radio &&
               pos.z > muro.min.z - Radio && pos.z < muro.max.z + Radio;
    });
}

float DistanciaRayo(Vector3 origen, Vector3 dir, Caverna cave) {
    float distancia = cave == Caverna::Anillos ? DistanciaAnillos({origen, dir}) : 100.0f;
    if (cave == Caverna::Laberinto) for (const auto& paso : Pasos) {
        const auto golpe = GetRayCollisionBox({origen, dir}, paso.muro);
        if (golpe.hit) distancia = std::min(distancia, golpe.distance);
    }
    const std::array<float, 3> p{origen.x, origen.y, origen.z};
    const std::array<float, 3> d{dir.x, dir.y, dir.z};
    const std::array<float, 3> minimo{Sala.min.x, Sala.min.y, Sala.min.z};
    const std::array<float, 3> maximo{Sala.max.x, Sala.max.y, Sala.max.z};
    for (int i = 0; i < 3; ++i) {
        if (d[i] > 0.0001f) distancia = std::min(distancia, (maximo[i] - p[i]) / d[i]);
        if (d[i] < -0.0001f) distancia = std::min(distancia, (minimo[i] - p[i]) / d[i]);
    }
    return distancia;
}

bool Visible(Vector3 origen, Vector3 destino, Caverna cave) {
    const Vector3 delta = Vector3Subtract(destino, origen);
    const float distancia = Vector3Length(delta);
    if (distancia <= 0.001f) return true;
    const Ray rayo{origen, Vector3Scale(delta, 1.0f / distancia)};
    if (cave == Caverna::Anillos) return DistanciaAnillos(rayo) >= distancia;
    return std::none_of(Pasos.begin(), Pasos.end(), [&](const auto& paso) {
        const auto golpe = GetRayCollisionBox(rayo, paso.muro);
        return golpe.hit && golpe.distance < distancia;
    });
}

template<class Ruta>
std::array<float, std::tuple_size_v<Ruta>> DistanciasRestantes(const Ruta& puntos, Vector3 meta) {
    std::array<float, std::tuple_size_v<Ruta>> distancias{};
    distancias.back() = Vector3Distance(puntos.back(), meta);
    for (std::size_t i = puntos.size() - 1; i > 0; --i) {
        distancias[i - 1] = distancias[i] + Vector3Distance(puntos[i - 1], puntos[i]);
    }
    return distancias;
}

template<class Ruta>
float DistanciaVisible(Vector3 pos, Vector3 meta, Caverna cave, const Ruta& ruta, const std::array<float, std::tuple_size_v<Ruta>>& restantes) {
    float mejor = 100 + Vector3Distance(pos, meta);
    for (std::size_t i = 0; i < ruta.size(); ++i) {
        if (Visible(pos, ruta[i], cave)) mejor = std::min(mejor, Vector3Distance(pos, ruta[i]) + restantes[i]);
    }
    return mejor;
}

float DistanciaRuta(Vector3 pos, Vector3 meta, Caverna cave) {
    if (Visible(pos, meta, cave)) return Vector3Distance(pos, meta);
    if (cave == Caverna::Anillos) {
        static const std::array<Vector3, 8> ruta{
            PolarAnillo(9.8f, 0.98f), PolarAnillo(7.7f, 0.98f), PolarAnillo(6.9f, 0.42f),
            PolarAnillo(6.7f, -0.16f), PolarAnillo(6.4f, -0.73f), PolarAnillo(6.0f, -1.38f), PolarAnillo(3.7f, -1.38f), LuzAnillos
        };
        static const auto restantes = DistanciasRestantes(ruta, LuzAnillos);
        return DistanciaVisible(pos, meta, cave, ruta, restantes);
    }
    static const auto restantes = DistanciasRestantes(Esquinas, Luz);
    return DistanciaVisible(pos, meta, cave, Esquinas, restantes);
}

std::array<float, Entradas> Sensar(const Estado& estado, Vector3 meta, Caverna cave, int paso) {
    const auto pos = estado.posicion;
    struct Lectura { Vector3 direccion; float intensidad; };
    std::array<Lectura, 1 + 4 + Senuelos.size()> focos{};
    std::size_t activos = 0;
    auto sumar = [&](Vector3 foco, float potencia, float base) {
        if (potencia <= 0 || !Visible(pos, foco, cave)) return;
        const auto delta = Vector3Subtract(foco, pos);
        focos[activos++] = {Vector3Normalize(delta), potencia / (base + Vector3LengthSqr(delta))};
    };
    sumar(meta, 48, 48);
    if (cave == Caverna::Anillos) {
        const float radio = std::hypot(pos.x - CentroAnillos.x, pos.z - CentroAnillos.z);
        for (const auto& reflejo : ReflejosAnillos()) {
            const float ventana = std::clamp(std::min(radio - reflejo.minimo, reflejo.maximo - radio) * 2, 0.0f, 1.0f);
            sumar(reflejo.posicion, ventana * 19.0f, 25);
        }
        for (const auto& senuelo : Senuelos) sumar(senuelo.posicion, Pulso(senuelo, paso) * 20.0f, 33);
    } else {
        for (const auto& paso : Pasos) {
            const auto foco = paso.reflejo;
            const float caraIluminada = std::clamp((pos.z - foco.z + 0.6f) / 2.0f, 0.0f, 1.0f);
            sumar(foco, caraIluminada * 18.0f, 30);
        }
    }
    const auto rumbo = estado.rumbo;
    const auto p = estado.cabeceo;
    const std::array<Vector3, 5> receptores{
        Adelante(rumbo - 0.72f, p), Adelante(rumbo, p), Adelante(rumbo + 0.72f, p),
        Adelante(rumbo, p + 0.59f), Adelante(rumbo, p - 0.59f)
    };
    std::array<float, Entradas> entrada{};
    for (int i = 0; i < 5; ++i) {
        float lectura = 0;
        for (std::size_t j = 0; j < activos; ++j) {
            const float relacion = std::max(0.0f, Vector3DotProduct(receptores[i], focos[j].direccion));
            lectura += focos[j].intensidad * relacion * relacion;
        }
        entrada[i] = std::min(1.0f, lectura);
    }
    for (int i = 0; i < 3; ++i) {
        const auto dir = Adelante(rumbo + (i - 1) * 0.60f, p);
        entrada[5 + i] = 1.0f - std::clamp(DistanciaRayo(pos, dir, cave) / 5.0f, 0.0f, 1.0f);
    }
    return entrada;
}

template <std::size_t N>
float Neurona(const std::array<float, N>& entrada, const std::array<float, N + 1>& pesos) {
    float suma = pesos.back();
    for (std::size_t i = 0; i < N; ++i) suma += entrada[i] * pesos[i];
    return std::tanh(suma);
}

void Evaluar(Mosca& mosca, Vector3 meta, Caverna cave, int paso) {
    mosca.estado.red = mosca.genoma.Evaluar(Sensar(mosca.estado, meta, cave, paso));
}

void Volar(Mosca& mosca, int paso, Vector3 meta, Caverna cave) {
    auto& estado = mosca.estado;
    const auto& accion = estado.red.salida;
    estado.rumbo = std::remainder(estado.rumbo + accion[0] * 1.65f * Dt, 2.0f * PI);
    estado.cabeceo += (accion[1] * 0.57f - estado.cabeceo) * 3.5f * Dt;
    const float velocidad = 2.35f + 1.55f * accion[2];
    const Vector3 destino = Vector3Add(estado.posicion, Vector3Scale(Adelante(estado.rumbo, estado.cabeceo), velocidad * Dt));
    Vector3 nueva{
        std::clamp(destino.x, Sala.min.x + Radio, Sala.max.x - Radio),
        std::clamp(destino.y, Sala.min.y + Radio, Sala.max.y - Radio),
        std::clamp(destino.z, Sala.min.z + Radio, Sala.max.z - Radio)
    };
    bool choque = destino.x != nueva.x || destino.y != nueva.y || destino.z != nueva.z;
    if (CercaMuro(nueva, cave)) {
        choque = true;
        nueva.z = estado.posicion.z;
        if (CercaMuro(nueva, cave)) {
            nueva.z = std::clamp(destino.z, Sala.min.z + Radio, Sala.max.z - Radio);
            nueva.x = estado.posicion.x;
            if (CercaMuro(nueva, cave)) nueva.z = estado.posicion.z;
        }
    }
    mosca.choques += choque;
    estado.posicion = nueva;
    mosca.distancia = DistanciaRuta(nueva, meta, cave);
    mosca.mejorDistancia = std::min(mosca.mejorDistancia, mosca.distancia);
    if (Vector3Distance(nueva, meta) <= RadioMeta && Visible(nueva, meta, cave)) mosca.llegada = paso;
}
}

Vector3 Adelante(float rumbo, float cabeceo) {
    const float horizontal = std::cos(cabeceo);
    return {std::sin(rumbo) * horizontal, std::sin(cabeceo), -std::cos(rumbo) * horizontal};
}

Activaciones Red::Evaluar(const std::array<float, Entradas>& entrada) const {
    Activaciones a;
    a.entrada = entrada;
    for (int i = 0; i < Ocultas; ++i) a.oculta[i] = Neurona(entrada, interna[i]);
    for (int i = 0; i < Salidas; ++i) a.salida[i] = Neurona(a.oculta, externa[i]);
    return a;
}

std::array<float, Entradas> Red::Gradiente(const Activaciones& a, int salida) const {
    std::array<float, Entradas> gradiente{};
    const float respuesta = a.salida[salida];
    for (int j = 0; j < Ocultas; ++j) {
        const float h = a.oculta[j];
        const float aporte = (1 - respuesta * respuesta) * externa[salida][j] * (1 - h * h);
        for (int i = 0; i < Entradas; ++i) gradiente[i] += aporte * interna[j][i];
    }
    return gradiente;
}

void Red::Cruzar(const Red& pareja, std::mt19937& azar) {
    std::bernoulli_distribution elegir(0.35);
    auto mezclar = [&](auto& capa, const auto& alternativa) {
        for (std::size_t j = 0; j < capa.size(); ++j) {
            for (std::size_t i = 0; i < capa[j].size(); ++i) {
                if (elegir(azar)) capa[j][i] = alternativa[j][i];
            }
        }
    };
    mezclar(interna, pareja.interna);
    mezclar(externa, pareja.externa);
}

float Red::Distancia(const Red& otra) const {
    float suma = 0;
    auto medir = [&](const auto& capa, const auto& alternativa) {
        for (std::size_t j = 0; j < capa.size(); ++j) {
            for (std::size_t i = 0; i < capa[j].size(); ++i) {
                const float diferencia = capa[j][i] - alternativa[j][i];
                suma += diferencia * diferencia;
            }
        }
    };
    medir(interna, otra.interna);
    medir(externa, otra.externa);
    return std::sqrt(suma / (Ocultas * (Entradas + 1) + Salidas * (Ocultas + 1)));
}

Vector3 Simulacion::Meta() const { return caverna == Caverna::Anillos ? LuzAnillos : Luz; }

void Red::Variar(std::mt19937& azar, float amplitud, float probabilidad) {
    std::uniform_real_distribution<float> chance(0, 1);
    std::normal_distribution<float> cambio(0, amplitud);
    auto variar = [&](auto& capa) {
        for (auto& neurona : capa) for (float& peso : neurona) {
            if (chance(azar) < probabilidad) peso = std::clamp(peso + cambio(azar), -3.0f, 3.0f);
        }
    };
    variar(interna);
    variar(externa);
}

float Mosca::Puntuacion() const {
    if (llegada) return 100.0f - static_cast<float>(llegada) / Frecuencia;
    return -0.77f * mejorDistancia - 0.23f * distancia - 0.012f * choques;
}

void Simulacion::Reiniciar(unsigned semilla) {
    azar.seed(semilla);
    resultados = {};
    generacion = 1;
    grabadaEn = 0;
    mejorLlegada = 0;
    racha = 0;
    finalizada = false;
    mejorPuntuacion = -10000;
    grabacion.clear();
    for (auto& mosca : moscas) {
        mosca.genoma = {};
        mosca.herencia = {};
        auto& red = mosca.genoma;
        red.Variar(azar, 0.30f, 1.0f);
        const float sesgo = caverna == Caverna::Anillos ? 0.62f : 1.0f;
        red.interna[0][0] -= 2.8f * sesgo;
        red.interna[0][2] += 2.8f * sesgo;
        red.interna[1][3] += 2.1f;
        red.interna[1][4] -= 2.1f;
        red.externa[0][0] += 1.6f;
        red.externa[1][1] += 1.15f;
    }
    ColocarMoscas();
}

void Simulacion::ColocarMoscas() {
    paso = 0;
    for (int i = 0; i < Poblacion; ++i) {
        auto& mosca = moscas[i];
        mosca.estado = {};
        mosca.estado.posicion = {-5.0f + (i % 5 - 2) * 0.23f, 2.65f + (i / 5) * 0.60f, 11.0f};
        mosca.estado.rumbo = 0.40f;
        if (caverna == Caverna::Anillos) {
            mosca.estado.posicion.x += 5.0f;
            mosca.estado.rumbo = 0.65f;
        }
        mosca.distancia = DistanciaRuta(mosca.estado.posicion, Meta(), caverna);
        mosca.mejorDistancia = mosca.distancia;
        mosca.choques = 0;
        mosca.llegada = 0;
        Evaluar(mosca, Meta(), caverna, paso);
        trayectorias[i].clear();
        trayectorias[i].reserve(DuracionRonda() * Frecuencia + 1);
        trayectorias[i].push_back(mosca.estado);
    }
}

void Simulacion::Paso() {
    if (Terminada()) return;
    ++paso;
    for (int i = 0; i < Poblacion; ++i) {
        auto& mosca = moscas[i];
        if (mosca.llegada) continue;
        Volar(mosca, paso, Meta(), caverna);
        Evaluar(mosca, Meta(), caverna, paso);
        trayectorias[i].push_back(mosca.estado);
    }
    if (paso == DuracionRonda() * Frecuencia) AvanzarGeneracion();
}

void Simulacion::AvanzarGeneracion() {
    std::array<int, Poblacion> orden{};
    std::iota(orden.begin(), orden.end(), 0);
    std::stable_sort(orden.begin(), orden.end(), [&](int a, int b) {
        return moscas[a].Puntuacion() > moscas[b].Puntuacion();
    });
    const int primero = orden.front();
    const auto& mejor = moscas[primero];
    const int llegadas = static_cast<int>(std::count_if(moscas.begin(), moscas.end(), [](const auto& m) { return m.llegada > 0; }));
    resultados[generacion - 1] = {mejor.Puntuacion(), llegadas};
    if (mejor.Puntuacion() > mejorPuntuacion) {
        mejorPuntuacion = mejor.Puntuacion();
        mejorLlegada = mejor.llegada;
        grabadaEn = generacion;
        grabacion = trayectorias[primero];
        genomaGrabado = mejor.genoma;
        herenciaGrabada = mejor.herencia;
    }
    racha = llegadas >= MetaPoblacion ? racha + 1 : 0;
    finalizada = generacion == Generaciones || racha == MetaRacha;
    if (finalizada) return;
    std::array<Red, 2> padres{moscas[orden[0]].genoma, moscas[orden[1]].genoma};
    std::array<Red, Poblacion> siguiente{};
    std::array<Herencia, Poblacion> herencia{};
    siguiente[orden[0]] = padres[0];
    siguiente[orden[1]] = padres[1];
    int hijo = 0;
    for (int i = 0; i < Poblacion; ++i) {
        if (i == orden[0] || i == orden[1]) continue;
        const auto& padre = padres[hijo % 2];
        siguiente[i] = padre;
        if (caverna == Caverna::Anillos && hijo >= 4) siguiente[i].Cruzar(padres[1 - hijo % 2], azar);
        const auto antesMutar = siguiente[i];
        const float escala = hijo < 4 ? (mejor.llegada ? 0.065f : 0.18f) :
                             hijo < 6 ? 0.22f : 0.43f;
        siguiente[i].Variar(azar, escala, 0.52f);
        herencia[i] = {antesMutar.Distancia(padre), siguiente[i].Distancia(antesMutar)};
        ++hijo;
    }
    for (int i = 0; i < Poblacion; ++i) {
        moscas[i].genoma = siguiente[i];
        moscas[i].herencia = herencia[i];
    }
    ++generacion;
    ColocarMoscas();
}

bool Autoprueba(Caverna caverna) {
    std::mt19937 azar(17);
    Red red{};
    red.Variar(azar, 0.45f, 1.0f);
    auto mezclada = red;
    mezclada.Cruzar(Red{}, azar);
    bool exito = mezclada.Distancia(red) > 0 && mezclada.Distancia(Red{}) > 0;
    std::array<float, Entradas> entrada{0.03f, 0.37f, 0.21f, 0.11f, 0.59f, 0.70f, 0.48f, 0.93f};
    const auto activaciones = red.Evaluar(entrada);
    constexpr float epsilon = 0.001f;
    float error = 0;
    for (int j = 0; j < Salidas; ++j) {
        const auto gradiente = red.Gradiente(activaciones, j);
        for (int i = 0; i < Entradas; ++i) {
            auto menor = entrada;
            auto mayor = entrada;
            menor[i] -= epsilon;
            mayor[i] += epsilon;
            const float numerico = (red.Evaluar(mayor).salida[j] - red.Evaluar(menor).salida[j]) / (2 * epsilon);
            error = std::max(error, std::abs(numerico - gradiente[i]));
        }
    }
    std::printf("gradiente 3x8 | error maximo %.6f\n", error);
    exito &= error < 0.0003f;
    for (unsigned semilla : {27u, 28u, 29u, 30u, 31u}) {
        Simulacion sim(caverna);
        sim.Reiniciar(semilla);
        int primera = 0;
        for (int i = 0; i < Generaciones * sim.DuracionRonda() * Frecuencia && !sim.Terminada(); ++i) {
            sim.Paso();
            if (!primera && std::any_of(sim.Moscas().begin(), sim.Moscas().end(),
                                        [](const Mosca& mosca) { return mosca.llegada > 0; })) {
                primera = sim.Generacion();
            }
        }
        const auto& historial = sim.Resultados();
        const auto& ultimo = historial[sim.Generacion() - 1];
        if (sim.Racha() == MetaRacha) {
            const auto fin = historial.begin() + sim.Generacion();
            exito &= std::all_of(fin - MetaRacha, fin, [](const Resultado& r) { return r.llegadas >= MetaPoblacion; });
        } else {
            exito &= sim.Generacion() == Generaciones;
        }
        std::printf("semilla %u | primera G%d | final G%d (%s) | llegadas %d -> %d | mejor %.2f s (G%d)\n",
                    semilla, primera, sim.Generacion(), sim.Racha() == MetaRacha ? "meta" : "limite",
                    historial.front().llegadas, ultimo.llegadas, sim.MejorLlegada() / float(Frecuencia), sim.GrabadaEn());
        const auto& cinta = sim.Grabacion();
        exito &= sim.Terminada() && !cinta.empty() && ultimo.puntuacion >= historial.front().puntuacion;
        for (const auto& estado : cinta) exito &= !CercaMuro(estado.posicion, caverna);
        if (sim.MejorLlegada()) {
            exito &= cinta.size() == static_cast<std::size_t>(sim.MejorLlegada() + 1) &&
                     Vector3Distance(cinta.back().posicion, sim.Meta()) <= RadioMeta;
        }
        if (semilla == SemillaInicial) exito &= sim.MejorLlegada() > 0;
    }
    return exito;
}
}
