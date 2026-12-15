#include "laboratorio.h"

#include "avion.h"
#include "raymath.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>

namespace Vision {
namespace {

constexpr unsigned char Fondo = 28;
constexpr unsigned char Pared = 72;

using Reloj = std::chrono::steady_clock;

double Microsegundos(Reloj::time_point inicio) {
    return std::chrono::duration<double, std::micro>(Reloj::now() - inicio).count();
}

Color Gris(unsigned char intensidad) {
    return {intensidad, intensidad, intensidad, 255};
}

int PixelesBlancos(RenderTexture2D destino) {
    Image imagen = LoadImageFromTexture(destino.texture);
    if (!imagen.data) return -1;
    const auto* colores = static_cast<const Color*>(imagen.data);
    const int total = imagen.width * imagen.height;
    const int blancos = std::count_if(colores, colores + total, [](Color c) { return c.r == 255; });
    UnloadImage(imagen);
    return blancos;
}

}

Laboratorio::~Laboratorio() {
    Descargar();
}

bool Laboratorio::Cargar(Vector3 origen, const Configuracion& ajustes) {
    if (!Valida(ajustes)) return false;
    Descargar();
    centro = origen;
    centroPared = Vector3Add(centro, {0, 0, 7});
    const float campoVertical = std::max(28.0f, 49.0f * ajustes.alto / ajustes.ancho);
    observador = {Vector3Add(centro, {0, 0, 46}), centro, {0, 1, 0}, campoVertical, CAMERA_ORTHOGRAPHIC};
    configuracion = ajustesSiguientes = ajustes;
    textura = LoadRenderTexture(ajustes.ancho, ajustes.alto);
    mascara = LoadRenderTexture(ajustes.ancho, ajustes.alto);
    if (!IsRenderTextureValid(textura) || !IsRenderTextureValid(mascara)) {
        Descargar();
        return false;
    }
    SetTextureFilter(textura.texture, TEXTURE_FILTER_POINT);
    modelos.Cargar("vision/modelos_vision.txt");
    metodo = modelos.Disponible() ? Metodo::Red : Metodo::Base;
    return true;
}

void Laboratorio::Descargar() {
    if (textura.id) UnloadRenderTexture(textura);
    if (mascara.id) UnloadRenderTexture(mascara);
    textura = {};
    mascara = {};
    iniciado = false;
    reproduccion.clear();
}

void Laboratorio::Iniciar(Avion& avion, Estimulo siguiente, bool pausaInicial) {
    configuracion = ajustesSiguientes;
    estimulo = siguiente;
    tick = 0;
    exportado = false;
    pausado = pausaInicial;
    iniciado = true;
    acumulado = 0;
    estado.clear();
    clip.clear();
    muestras.clear();
    historial.clear();
    reproduccion.clear();
    sensor.Reiniciar(configuracion.ancho, configuracion.alto);
    pixeles.resize(static_cast<std::size_t>(configuracion.ancho) * configuracion.alto);
    ticksEnsayo = 6 * FrecuenciaSimulacion;
    const float jitter = float((static_cast<unsigned>(configuracion.semilla) * 2654435761u) >> 24) / 128.0f - 1.0f;
    inicioEnsayo = Vector3Add(centro, {configuracion.posicionInicial + jitter, 0, 0});
    float rumbo = 90;
    if (estimulo == Estimulo::Derecha || estimulo == Estimulo::Izquierda) {
        const float signo = estimulo == Estimulo::Derecha ? 1.0f : -1.0f;
        inicioEnsayo.x -= signo * 17.0f;
        rumbo *= signo;
        ticksEnsayo = FrecuenciaSimulacion + static_cast<int>(std::ceil(34.0f / configuracion.velocidad * FrecuenciaSimulacion));
    }
    const int paso = configuracion.pasoMuestreo;
    ticksEnsayo = (ticksEnsayo + paso - 1) / paso * paso;
    ticksProgramados = ticksEnsayo;
    muestras.reserve(1 + ticksEnsayo / paso);
    clip.reserve((1 + ticksEnsayo / paso) * pixeles.size());
    avion.ColocarEnLaboratorio(inicioEnsayo, rumbo);
    seguimiento = {Vector3Add(inicioEnsayo, {-11, 7, 16}), inicioEnsayo, {0, 1, 0}, 50, CAMERA_PERSPECTIVE};
    Capturar(avion);
}

int Laboratorio::Controles() const {
    return (IsKeyDown(KEY_A) ? 1 : 0) | (IsKeyDown(KEY_D) ? 2 : 0) |
           (IsKeyDown(KEY_W) ? 4 : 0) | (IsKeyDown(KEY_S) ? 8 : 0);
}

void Laboratorio::Actualizar(Avion& avion, float dt) {
    bool ajustesCambiaron = false;
    if (IsKeyPressed(KEY_O)) {
        ajustesSiguientes.oclusion = !ajustesSiguientes.oclusion;
        ajustesCambiaron = true;
    }
    if (IsKeyPressed(KEY_V)) {
        ajustesSiguientes.velocidad = ajustesSiguientes.velocidad < 12 ? 12 :
                                      ajustesSiguientes.velocidad < 18 ? 18 : 7;
        ajustesCambiaron = true;
    }
    if (IsKeyPressed(KEY_C)) {
        ajustesSiguientes.contraste = ajustesSiguientes.contraste > 100 ? 64 :
                                      ajustesSiguientes.contraste > 40 ? 24 : 164;
        ajustesCambiaron = true;
    }
    if (IsKeyPressed(KEY_I)) {
        ajustesSiguientes.posicionInicial = ajustesSiguientes.posicionInicial < 2 ?
                                           ajustesSiguientes.posicionInicial + 2 : -2;
        ajustesCambiaron = true;
    }
    if (IsKeyPressed(KEY_G)) {
        ajustesSiguientes.semilla = (ajustesSiguientes.semilla + 1) % 1000000;
        ajustesCambiaron = true;
    }
    if (IsKeyPressed(KEY_R)) {
        const auto siguientes = ajustesSiguientes;
        auto comandos = reproduccion.empty() ? historial : reproduccion;
        const int duracion = estimulo == Estimulo::Manual && reproduccion.empty() ?
                             (muestras.empty() ? 0 : muestras.back().tick) : ticksEnsayo;
        ajustesSiguientes = configuracion;
        Iniciar(avion, estimulo, true);
        ajustesSiguientes = siguientes;
        if (estimulo == Estimulo::Manual || !comandos.empty()) reproduccion = std::move(comandos);
        ticksEnsayo = duracion;
    }
    if (IsKeyPressed(KEY_ONE)) Iniciar(avion, Estimulo::Izquierda);
    if (IsKeyPressed(KEY_TWO)) Iniciar(avion, Estimulo::Derecha);
    if (IsKeyPressed(KEY_THREE)) Iniciar(avion, Estimulo::Inmovil);
    if (IsKeyPressed(KEY_FOUR)) Iniciar(avion, Estimulo::Vacio);
    if (IsKeyPressed(KEY_FIVE)) Iniciar(avion, Estimulo::Manual);
    if (ajustesCambiaron) estado = "Ajustes listos para el proximo ensayo (1-5)";
    if (IsKeyPressed(KEY_E)) Exportar();
    if (IsKeyPressed(KEY_M)) {
        switch (metodo) {
            case Metodo::Base: metodo = modelos.Disponible() ? Metodo::Lineal : Metodo::DifusoInicial; break;
            case Metodo::Lineal: metodo = Metodo::Red; break;
            case Metodo::Red: metodo = Metodo::DifusoInicial; break;
            case Metodo::DifusoInicial: metodo = modelos.Disponible() ? Metodo::Difuso : Metodo::Base; break;
            case Metodo::Difuso: metodo = Metodo::Base; break;
        }
    }
    if (IsKeyPressed(KEY_SPACE)) {
        pausado = !pausado;
        acumulado = 0;
    }
    if (IsKeyPressed(KEY_PERIOD)) {
        pausado = true;
        acumulado = 0;
        const int siguiente = (tick / configuracion.pasoMuestreo + 1) * configuracion.pasoMuestreo;
        while (tick < siguiente && Paso(avion)) {}
    }
    if (pausado || !iniciado || tick >= ticksEnsayo) return;
    acumulado += std::min(dt, 0.10f);
    while (acumulado >= Dt && Paso(avion)) acumulado -= Dt;
}

bool Laboratorio::Paso(Avion& avion) {
    if (!iniciado || tick >= ticksEnsayo) return false;
    const int mando = static_cast<std::size_t>(tick) < reproduccion.size() ? reproduccion[tick] : Controles();
    Avanzar(avion, mando);
    if (iniciado && tick == ticksEnsayo && !exportado) Exportar();
    return true;
}

bool Laboratorio::GenerarLote(Avion& avion, bool entrenamiento, const std::string& destino) {
    rutaExportacion = destino;
    const auto base = configuracion;
    const int repeticiones = entrenamiento ? 12 : 1;
    for (int i = 0; i < repeticiones; ++i) {
        auto ajustes = base;
        if (entrenamiento) {
            ajustes.semilla = i + 1;
            ajustes.velocidad = i >= 9 ? 18.0f : (i % 2 == 0 ? 7.0f : 12.0f);
            constexpr int contrastes[] = {164, 64, 24};
            ajustes.contraste = contrastes[i % 3];
            ajustes.posicionInicial = float(i % 3 - 1) * 2;
        }
        for (const auto escenario : {false, true}) {
            ajustes.oclusion = escenario;
            ajustesSiguientes = ajustes;
            for (const auto caso : {Estimulo::Izquierda, Estimulo::Derecha, Estimulo::Inmovil, Estimulo::Vacio}) {
                if (!entrenamiento && escenario && caso != Estimulo::Derecha) continue;
                Iniciar(avion, caso, true);
                while (Paso(avion)) {}
                if (!exportado) return false;
            }
        }
    }
    return true;
}

void Laboratorio::Avanzar(Avion& avion, int controles) {
    ++tick;
    if (estimulo == Estimulo::Manual) {
        historial.push_back(controles);
        const int giro = !!(controles & 2) - !!(controles & 1);
        const int ascenso = !!(controles & 4) - !!(controles & 8);
        avion.VolarEnLaboratorio(Dt, giro, ascenso, configuracion.velocidad);
    } else if (estimulo == Estimulo::Derecha || estimulo == Estimulo::Izquierda) {
        const float tiempo = std::max(0.0f, (tick - FrecuenciaSimulacion / 2) * Dt);
        const float distancia = std::min(34.0f, tiempo * configuracion.velocidad);
        Vector3 posicion = inicioEnsayo;
        posicion.x += (estimulo == Estimulo::Derecha ? distancia : -distancia);
        avion.SetPosicion(posicion);
    }
    seguimiento.target = Vector3Lerp(seguimiento.target, avion.GetPosicion(), 0.12f);
    const float signo = estimulo == Estimulo::Izquierda ? -1.0f : 1.0f;
    seguimiento.position = Vector3Add(seguimiento.target, {-11 * signo, 7, 16});
    if (tick % configuracion.pasoMuestreo == 0) Capturar(avion);
}

void Laboratorio::RenderizarObservador(RenderTexture2D destino, const Avion& avion, Color fondo,
                                       Color colorAvion, Color colorPared, bool incluirPared) const {
    BeginTextureMode(destino);
    ClearBackground(fondo);
    BeginMode3D(observador);
    if (incluirPared) DrawCubeV(centroPared, TamanoPared, colorPared);
    if (estimulo != Estimulo::Vacio) avion.DibujarCuerpo(colorAvion, true);
    EndMode3D();
    EndTextureMode();
}

const char* Laboratorio::Etiqueta(const Muestra& muestra) const {
    if (muestras.empty() || muestra.pixelesVisibles < 0) return "ambigua";
    const auto& anterior = muestras.back();
    if (anterior.pixelesVisibles < 0) return "ambigua";
    if (anterior.pixelesVisibles == 0 && muestra.pixelesVisibles == 0) return "sin_movimiento_visible";
    if (anterior.visibilidad < 0.25f || muestra.visibilidad < 0.25f) return "ambigua";
    const float desplazamiento = muestra.x - anterior.x;
    if (std::abs(desplazamiento) < 0.15f) return "sin_movimiento_visible";
    return desplazamiento < 0 ? "izquierda" : "derecha";
}

void Laboratorio::Capturar(const Avion& avion) {
    Muestra muestra;
    muestra.tick = tick;
    muestra.presente = estimulo != Estimulo::Vacio;
    muestra.x = GetWorldToScreenEx(avion.GetPosicion(), observador, configuracion.ancho, configuracion.alto).x;
    auto inicio = Reloj::now();
    RenderizarObservador(textura, avion, Gris(Fondo), Gris(Fondo + configuracion.contraste),
                         Gris(Pared), configuracion.oclusion);
    Image imagen = LoadImageFromTexture(textura.texture);
    if (!imagen.data) {
        estado = "Error al leer la camara";
        pausado = true;
        iniciado = false;
        return;
    }
    const auto* colores = static_cast<const Color*>(imagen.data);
    for (int y = 0; y < imagen.height; ++y) {
        const int origen = (imagen.height - 1 - y) * imagen.width;
        const int destino = y * imagen.width;
        for (int x = 0; x < imagen.width; ++x) pixeles[destino + x] = colores[origen + x].r;
    }
    UnloadImage(imagen);
    muestra.capturaUs = Microsegundos(inicio);

    inicio = Reloj::now();
    muestra.evidencia = sensor.Actualizar(pixeles);
    muestra.inferenciaUs = Microsegundos(inicio);

    const auto entradas = FormarEntradas(muestra.evidencia, configuracion.ancho);
    const bool par = muestra.evidencia.tienePar;
    if (modelos.Disponible()) {
        inicio = Reloj::now();
        muestra.lineal = modelos.Inferir(entradas, false, par);
        muestra.linealUs = Microsegundos(inicio);
        inicio = Reloj::now();
        muestra.red = modelos.Inferir(entradas, true, par);
        muestra.redUs = Microsegundos(inicio);
    }
    inicio = Reloj::now();
    muestra.difusoInicial = EvaluarDifuso(entradas, DifusoInicial, par);
    muestra.difusoInicialUs = Microsegundos(inicio);
    inicio = Reloj::now();
    muestra.difuso = EvaluarDifuso(entradas, modelos.Parametros(), par);
    muestra.difusoUs = Microsegundos(inicio);

    inicio = Reloj::now();
    if (muestra.presente) {
        RenderizarObservador(mascara, avion, BLACK, WHITE, BLACK, false);
        muestra.pixelesSinPared = PixelesBlancos(mascara);
        muestra.pixelesVisibles = muestra.pixelesSinPared;
        if (configuracion.oclusion && muestra.pixelesSinPared > 0) {
            RenderizarObservador(mascara, avion, BLACK, WHITE, BLACK, true);
            muestra.pixelesVisibles = PixelesBlancos(mascara);
        }
    }
    muestra.visibilidad = muestra.pixelesVisibles > 0 ?
                           float(muestra.pixelesVisibles) / muestra.pixelesSinPared : 0;
    muestra.referencia = Etiqueta(muestra);
    muestra.referenciaUs = Microsegundos(inicio);

    clip.insert(clip.end(), pixeles.begin(), pixeles.end());
    muestras.push_back(muestra);
}

}
