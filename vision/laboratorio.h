#ifndef LABORATORIO_VISION_H
#define LABORATORIO_VISION_H

#include "raylib.h"
#include "levels/vision_config.h"
#include "sensor_movimiento.h"
#include "modelos.h"

#include <string>
#include <vector>

class Avion;

namespace Vision {

enum class Estimulo { Derecha, Izquierda, Inmovil, Vacio, Manual };

class Laboratorio {
public:
    ~Laboratorio();

    bool Cargar(Vector3 origen, const Configuracion& ajustes);
    void Descargar();
    void Actualizar(Avion& avion, float dt);
    void Dibujar(const Avion& avion, bool natural, int ancho, int alto) const;
    void Iniciar(Avion& avion, Estimulo estimulo, bool pausado = false);
    bool Paso(Avion& avion);
    bool Exportar();
    bool RepetirArchivo(Avion& avion, const char* ruta);
    bool GenerarLote(Avion& avion, bool entrenamiento, const std::string& destino);

private:
    static constexpr int FrecuenciaSimulacion = 60;
    static constexpr float Dt = 1.0f / FrecuenciaSimulacion;
    static constexpr Vector3 TamanoPared{10, 10, 3};

    struct Muestra {
        int tick = 0;
        float x = 0;
        float visibilidad = 0;
        int pixelesVisibles = 0;
        int pixelesSinPared = 0;
        bool presente = false;
        const char* referencia = "ambigua";
        Evidencia evidencia;
        Salida lineal, red;
        Reglas difusoInicial, difuso;
        double linealUs = 0, redUs = 0, difusoInicialUs = 0, difusoUs = 0;
        double capturaUs = 0;
        double inferenciaUs = 0;
        double referenciaUs = 0;
    };

    void Avanzar(Avion& avion, int controles);
    void Capturar(const Avion& avion);
    void RenderizarObservador(RenderTexture2D destino, const Avion& avion, Color fondo,
                              Color colorAvion, Color colorPared, bool incluirPared) const;
    const char* Etiqueta(const Muestra& muestra) const;
    enum class Metodo { Base, Lineal, Red, DifusoInicial, Difuso };
    Decision Prediccion(const Muestra& muestra) const;
    void DibujarPanel(int ancho, int alto) const;
    void DibujarRed(const Salida& salida, float x, float y) const;
    void DibujarReglas(const Reglas& reglas, const ParametrosDifusos& parametros, float x, float y) const;
    int Controles() const;

    Configuracion configuracion;
    Configuracion ajustesSiguientes;
    RenderTexture2D textura{};
    RenderTexture2D mascara{};
    Camera3D observador{};
    Camera3D seguimiento{};
    Vector3 centro{};
    Vector3 inicioEnsayo{};
    Vector3 centroPared{};
    SensorMovimiento sensor;
    Modelos modelos;
    Metodo metodo = Metodo::Red;
    std::vector<std::uint8_t> clip;
    std::vector<Muestra> muestras;
    std::vector<int> historial;
    std::vector<int> reproduccion;
    std::vector<std::uint8_t> pixeles;
    int tick = 0;
    int ticksEnsayo = 0;
    int ticksProgramados = 0;
    Estimulo estimulo = Estimulo::Derecha;
    bool pausado = false;
    bool iniciado = false;
    bool exportado = false;
    float acumulado = 0;
    std::string estado;
    std::string rutaExportacion = "ensayos_vision";
};

}

#endif
