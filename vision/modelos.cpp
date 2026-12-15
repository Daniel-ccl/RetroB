#include "modelos.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <locale>
#include <ostream>
#include <string>
#include <type_traits>

namespace Vision {
namespace {

constexpr std::array<Decision, 4> Decisiones{
    Decision::Izquierda, Decision::Derecha, Decision::SinMovimiento, Decision::Abstencion};

double Rampa(double x, double inicio, double fin) {
    return std::clamp((x - inicio) / (fin - inicio), 0.0, 1.0);
}

template<class T, std::size_t N>
bool Leer(std::istream& archivo, std::array<T, N>& datos) {
    for (auto& valor : datos) {
        if constexpr (std::is_same_v<T, double>) {
            if (!(archivo >> valor) || !std::isfinite(valor)) return false;
        } else {
            if (!Leer(archivo, valor)) return false;
        }
    }
    return true;
}

template<std::size_t N>
double Producto(const std::array<double, N>& x, const std::array<double, N>& w, double b) {
    for (std::size_t i = 0; i < N; ++i) b += x[i] * w[i];
    return b;
}

}

Entradas FormarEntradas(const Evidencia& evidencia, int ancho) {
    return {evidencia.actividad, evidencia.balance, double(evidencia.desplazamiento) / ancho};
}

Reglas EvaluarDifuso(const Entradas& x, const ParametrosDifusos& p, bool tienePar) {
    Reglas r;
    if (!tienePar) {
        r.fuerzas[3] = 1;
        return r;
    }
    const double movimiento = Rampa(x[0], p[0], p[1]);
    const double equilibrio = Rampa(x[1], p[2], p[3]);
    const double direccion = Rampa(std::abs(x[2]), p[4], p[5]);
    const double fuerza = std::min({movimiento, equilibrio, direccion});
    r.pertenencias = {movimiento, equilibrio, direccion};
    r.fuerzas[0] = x[2] < 0 ? fuerza : 0;
    r.fuerzas[1] = x[2] > 0 ? fuerza : 0;
    r.fuerzas[2] = 1.0 - Rampa(x[0], 0, p[0]);
    const auto mejor = std::max_element(r.fuerzas.begin(), r.fuerzas.begin() + 3);
    r.fuerzas[3] = 1 - *mejor;
    if (*mejor >= p[6] && *mejor > r.fuerzas[3]) r.decision = Decisiones[mejor - r.fuerzas.begin()];
    return r;
}

bool Modelos::Cargar(const char* ruta) {
    *this = Modelos{};
    std::ifstream archivo(ruta);
    archivo.imbue(std::locale::classic());
    std::string magia, act, bal, dx, izq, der, quieto, abstiene;
    int version = 0, ocultas = 0;
    if (!(archivo >> magia >> version >> ocultas >> act >> bal >> dx >> izq >> der >> quieto >> abstiene) ||
        magia != "RETROB_VISION" || version != 1 || ocultas != NodosOcultos ||
        act != "actividad" || bal != "balance" || dx != "dx_normalizada" ||
        izq != "izquierda" || der != "derecha" || quieto != "sin_movimiento_visible" || abstiene != "abstencion") return false;
    ParametrosDifusos candidato{};
    if (!Leer(archivo, media) || !Leer(archivo, escala) ||
        !Leer(archivo, lineal) || !Leer(archivo, sesgoLineal) || !Leer(archivo, primera) ||
        !Leer(archivo, sesgoPrimera) || !Leer(archivo, segunda) || !Leer(archivo, sesgoSegunda) ||
        !Leer(archivo, candidato)) return false;
    if (std::any_of(escala.begin(), escala.end(), [](double x) { return x <= 0; }) ||
        candidato[0] <= 0 || candidato[1] <= candidato[0] ||
        candidato[2] < 0 || candidato[3] <= candidato[2] || candidato[3] > 1 ||
        candidato[4] < 0 || candidato[5] <= candidato[4] || candidato[6] < 0 || candidato[6] > 1) return false;
    parametros = candidato;
    cargado = true;
    return true;
}

Salida Modelos::Inferir(const Entradas& x, bool red, bool tienePar) const {
    Salida salida;
    if (!cargado || !tienePar) return salida;
    for (std::size_t i = 0; i < x.size(); ++i) salida.normalizadas[i] = (x[i] - media[i]) / escala[i];
    if (red) {
        for (std::size_t i = 0; i < primera.size(); ++i) {
            salida.oculta[i] = std::tanh(Producto(salida.normalizadas, primera[i], sesgoPrimera[i]));
        }
    }
    for (std::size_t i = 0; i < salida.valores.size(); ++i) {
        salida.valores[i] = red ? Producto(salida.oculta, segunda[i], sesgoSegunda[i])
                               : Producto(salida.normalizadas, lineal[i], sesgoLineal[i]);
    }
    const auto maximo = std::max_element(salida.valores.begin(), salida.valores.end());
    salida.decision = Decisiones[maximo - salida.valores.begin()];
    return salida;
}

bool VerificarParidad(const Modelos& modelos, const char* ruta, std::ostream& salida) {
    std::ifstream archivo(ruta);
    archivo.imbue(std::locale::classic());
    double error = 0;
    int n = 0;
    while (archivo >> std::ws && archivo.peek() != EOF) {
        Entradas x{};
        Salida lineal, red;
        std::array<double, 4> difuso{};
        int par = 0;
        if (!(archivo >> par) || !Leer(archivo, x) || !Leer(archivo, lineal.valores) ||
            !Leer(archivo, red.oculta) || !Leer(archivo, red.valores) || !Leer(archivo, difuso)) return false;
        const auto l = modelos.Inferir(x, false, par != 0);
        const auto m = modelos.Inferir(x, true, par != 0);
        const auto f = EvaluarDifuso(x, modelos.Parametros(), par != 0);
        for (std::size_t i = 0; i < red.valores.size(); ++i) {
            error = std::max({error, std::abs(l.valores[i] - lineal.valores[i]),
                             std::abs(m.valores[i] - red.valores[i]), std::abs(f.fuerzas[i] - difuso[i])});
        }
        for (std::size_t i = 0; i < red.oculta.size(); ++i) {
            error = std::max(error, std::abs(m.oculta[i] - red.oculta[i]));
        }
        ++n;
    }
    salida << n << " muestras; error absoluto maximo: " << error << " (tolerancia 1e-6)\n";
    return n > 0 && error <= 1e-6;
}

}
