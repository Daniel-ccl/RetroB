#include "laboratorio.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <locale>
#include <utility>

namespace Vision {
namespace {

const char* NombreEstimulo(Estimulo estimulo) {
    switch (estimulo) {
        case Estimulo::Derecha: return "derecha";
        case Estimulo::Izquierda: return "izquierda";
        case Estimulo::Inmovil: return "inmovil";
        case Estimulo::Vacio: return "vacio";
        case Estimulo::Manual: return "manual";
    }
    return "";
}

}

bool Laboratorio::RepetirArchivo(Avion& avion, const char* ruta) {
    std::ifstream archivo(ruta);
    archivo.imbue(std::locale::classic());
    std::string magia;
    int version = 0, tipo = 0, duracion = 0;
    Vector3 origen{};
    Configuracion cfg;
    if (!(archivo >> magia >> version >> tipo >> duracion >> origen.x >> origen.y >> origen.z
                  >> cfg.ancho >> cfg.alto >> cfg.pasoMuestreo >> cfg.contraste >> cfg.semilla
                  >> cfg.velocidad >> cfg.posicionInicial >> cfg.oclusion) ||
        magia != "RETROB_ENSAYO" || version != 1 || tipo < 0 || tipo > static_cast<int>(Estimulo::Manual) ||
        duracion < 0 || duracion > 640 || !Valida(cfg) || duracion % cfg.pasoMuestreo != 0 ||
        !std::isfinite(origen.x) || !std::isfinite(origen.y) || !std::isfinite(origen.z)) {
        return false;
    }
    std::vector<int> controles;
    if (tipo == static_cast<int>(Estimulo::Manual)) {
        controles.resize(duracion);
        for (auto& mando : controles) {
            if (!(archivo >> mando) || mando < 0 || mando > 15) return false;
        }
    }

    if (!Cargar(origen, cfg)) return false;
    Iniciar(avion, static_cast<Estimulo>(tipo), true);
    ticksEnsayo = duracion;
    reproduccion = std::move(controles);
    return iniciado;
}

bool Laboratorio::Exportar() {
    if (muestras.empty()) return false;
    if (exportado) {
        estado = "Ensayo ya exportado";
        return true;
    }
    const std::filesystem::path base(rutaExportacion);
    const auto tiempo = std::chrono::system_clock::now().time_since_epoch().count();
    std::string id = std::to_string(tiempo);
    auto destino = base / id;
    std::error_code error;
    std::filesystem::create_directories(base, error);
    if (error || !std::filesystem::create_directory(destino, error)) {
        estado = "Error al crear la carpeta de exportacion";
        return false;
    }

    std::ofstream video(destino / "clip.gray", std::ios::binary);
    std::ofstream metadatos(destino / "ensayo.csv");
    std::ofstream mandos(destino / "mandos.csv");
    std::ofstream repeticion(destino / "repeticion.txt");
    repeticion.imbue(std::locale::classic());
    metadatos.imbue(std::locale::classic());
    metadatos << std::setprecision(9);
    video.write(reinterpret_cast<const char*>(clip.data()), clip.size());
    metadatos << "id_ensayo,estimulo,semilla,velocidad,contraste,inicio_x_config,inicio_x_real,"
                 "occlusion,ancho,alto,hz,paso_ticks,origen_x,origen_y,origen_z,completo,"
                 "tick,tiempo_s,presente,x_proyectada,visibilidad,pixeles_visibles,pixeles_sin_pared,"
                 "referencia,prediccion,actividad,balance,desplazamiento,centro_aparicion,centro_desaparicion,"
                 "captura_us,inferencia_us,referencia_us,lineal,red,difuso_inicial,difuso,"
                 "lineal_us,red_us,difuso_inicial_us,difuso_us\n";
    const auto& cfg = configuracion;
    for (const auto& m : muestras) {
        const auto& e = m.evidencia;
        metadatos << id << ',' << NombreEstimulo(estimulo) << ',' << cfg.semilla << ',' << cfg.velocidad
                  << ',' << cfg.contraste << ',' << cfg.posicionInicial << ',' << inicioEnsayo.x << ',' << cfg.oclusion
                  << ',' << cfg.ancho << ',' << cfg.alto << ',' << float(FrecuenciaSimulacion) / cfg.pasoMuestreo
                  << ',' << cfg.pasoMuestreo << ',' << centro.x << ',' << centro.y << ',' << centro.z
                  << ',' << (tick == ticksProgramados)
                  << ',' << m.tick << ',' << double(m.tick) / FrecuenciaSimulacion
                  << ',' << m.presente << ',' << m.x << ',' << m.visibilidad << ',' << m.pixelesVisibles
                  << ',' << m.pixelesSinPared << ',' << m.referencia << ',' << Nombre(e.decision)
                  << ',' << e.actividad << ',' << e.balance << ',' << e.desplazamiento
                  << ',' << e.centroAparicion << ',' << e.centroDesaparicion
                  << ',' << m.capturaUs << ',' << m.inferenciaUs << ',' << m.referenciaUs << ',';
        if (modelos.Disponible()) {
            metadatos << Nombre(m.lineal.decision) << ',' << Nombre(m.red.decision) << ','
                      << Nombre(m.difusoInicial.decision) << ',' << Nombre(m.difuso.decision) << ','
                      << m.linealUs << ',' << m.redUs << ',' << m.difusoInicialUs << ',' << m.difusoUs;
        } else {
            metadatos << ",," << Nombre(m.difusoInicial.decision) << ",,,," << m.difusoInicialUs << ',';
        }
        metadatos << '\n';
    }
    mandos << "tick,mascara\n";
    for (std::size_t i = 0; i < historial.size(); ++i) {
        mandos << i + 1 << ',' << historial[i] << '\n';
    }
    repeticion << std::setprecision(9)
               << "RETROB_ENSAYO 1 " << static_cast<int>(estimulo) << ' ' << muestras.back().tick << '\n'
               << centro.x << ' ' << centro.y << ' ' << centro.z << '\n'
               << cfg.ancho << ' ' << cfg.alto << ' ' << cfg.pasoMuestreo << ' ' << cfg.contraste << ' '
               << cfg.semilla << ' ' << cfg.velocidad << ' ' << cfg.posicionInicial << ' ' << cfg.oclusion << '\n';
    for (int i = 0; i < muestras.back().tick && static_cast<std::size_t>(i) < historial.size(); ++i) {
        repeticion << historial[i] << '\n';
    }
    repeticion.close();
    video.close();
    metadatos.close();
    mandos.close();
    exportado = video && metadatos && mandos && repeticion && tick == ticksEnsayo;
    if (video && metadatos && mandos && repeticion) {
        estado = "Exportado: " + destino.string();
        return true;
    }
    std::filesystem::remove_all(destino, error);
    estado = "Error al guardar el ensayo";
    return false;
}

}
