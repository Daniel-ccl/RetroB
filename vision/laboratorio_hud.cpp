#include "laboratorio.h"

#include "avion.h"
#include "ui.h"

#include <algorithm>
#include <string_view>

namespace Vision {
void Laboratorio::Dibujar(const Avion& avion, bool natural, int ancho, int alto) const {
    ClearBackground(natural ? Color{102, 135, 156, 255} : Color{12, 17, 23, 255});
    if (!iniciado) {
        if (!estado.empty()) UI::DibujarTexto(estado.c_str(), {24, 24}, 18, WHITE);
        return;
    }
    if (!natural) {
        DibujarPanel(ancho, alto);
        return;
    }
    BeginMode3D(seguimiento);
    DrawPlane({centro.x, 0, centro.z}, {240, 240}, {57, 68, 65, 255});
    if (configuracion.oclusion) DrawCubeV(centroPared, TamanoPared, {101, 90, 78, 255});
    if (estimulo != Estimulo::Vacio) avion.DibujarCuerpo(WHITE, false);
    EndMode3D();
}

Decision Laboratorio::Prediccion(const Muestra& m) const {
    switch (metodo) {
        case Metodo::Base: return m.evidencia.decision;
        case Metodo::Lineal: return m.lineal.decision;
        case Metodo::Red: return m.red.decision;
        case Metodo::DifusoInicial: return m.difusoInicial.decision;
        case Metodo::Difuso: return m.difuso.decision;
    }
    return Decision::Abstencion;
}

void Laboratorio::DibujarRed(const Salida& salida, float x, float y) const {
    constexpr std::array<const char*, 3> entradas{"Act.", "Balance", "Dx"};
    constexpr std::array<const char*, 4> salidas{"Izq.", "Der.", "Quieto", "Abst."};
    const auto dibujarNodo = [](Vector2 p, double valor) {
        const Color color = valor >= 0 ? SKYBLUE : ORANGE;
        DrawCircleV(p, 8, Fade(color, 0.2f + 0.8f * std::min(1.0, std::abs(valor))));
    };
    for (std::size_t i = 0; i < entradas.size(); ++i) {
        const Vector2 p{x + 104, y + 30 + i * 46.0f};
        if (metodo == Metodo::Red) {
            for (std::size_t j = 0; j < salida.oculta.size(); ++j) {
                DrawLineV(p, {x + 223, y + j * 25.0f}, Fade(LIGHTGRAY, 0.20f));
            }
        } else {
            for (std::size_t j = 0; j < salidas.size(); ++j) {
                DrawLineV(p, {x + 335, y + 17 + j * 46.0f}, Fade(LIGHTGRAY, 0.20f));
            }
        }
        UI::DibujarTexto(TextFormat("%s %+.2f", entradas[i], salida.normalizadas[i]), {x, p.y - 8}, 14, WHITE);
        dibujarNodo(p, salida.normalizadas[i]);
    }
    if (metodo == Metodo::Red) {
        for (std::size_t j = 0; j < salida.oculta.size(); ++j) {
            const Vector2 p{x + 223, y + j * 25.0f};
            for (std::size_t k = 0; k < salidas.size(); ++k) {
                DrawLineV(p, {x + 335, y + 17 + k * 46.0f}, Fade(LIGHTGRAY, 0.20f));
            }
            dibujarNodo(p, salida.oculta[j]);
            UI::DibujarTexto(TextFormat("%+.2f", salida.oculta[j]), {p.x + 14, p.y - 8}, 13, WHITE);
        }
    }
    for (std::size_t k = 0; k < salidas.size(); ++k) {
        const Vector2 p{x + 335, y + 17 + k * 46.0f};
        dibujarNodo(p, salida.valores[k]);
        UI::DibujarTexto(TextFormat("%s %+.2f", salidas[k], salida.valores[k]), {p.x + 16, p.y - 8}, 15, WHITE);
    }
}

void Laboratorio::DibujarReglas(const Reglas& reglas, const ParametrosDifusos& parametros, float x, float y) const {
    constexpr std::array<const char*, 3> pertenencias{"Movimiento", "Balance", "Direccion"};
    constexpr std::array<const char*, 4> nombres{"Izquierda", "Derecha", "Sin movimiento", "Abstencion"};
    for (std::size_t i = 0; i < pertenencias.size(); ++i) {
        UI::DibujarTexto(TextFormat("%s [%.4g, %.4g] = %.2f", pertenencias[i],
                         parametros[2 * i], parametros[2 * i + 1], reglas.pertenencias[i]), {x, y + i * 23.0f}, 15, WHITE);
    }
    for (std::size_t i = 0; i < nombres.size(); ++i) {
        const float py = y + 84 + i * 23.0f;
        UI::DibujarTexto(TextFormat("%s %.2f", nombres[i], reglas.fuerzas[i]), {x, py}, 15, WHITE);
        DrawRectangle(int(x + 170), int(py + 3), 135, 9, DARKGRAY);
        DrawRectangle(int(x + 170), int(py + 3), int(135 * reglas.fuerzas[i]), 9, SKYBLUE);
    }
    UI::DibujarTexto(TextFormat("Umbral %.2f", parametros[6]), {x + 325, y + 84}, 15, LIGHTGRAY);
}

void Laboratorio::DibujarPanel(int ancho, int alto) const {
    const float x = 24, y = 63;
    const float panelAncho = ancho * 0.57f - x * 2;
    const float panelAlto = std::min(alto * 0.54f, panelAncho * configuracion.alto / configuracion.ancho);
    const float escala = std::min(panelAncho / configuracion.ancho, panelAlto / configuracion.alto);
    const float w = escala * configuracion.ancho;
    const float h = escala * configuracion.alto;
    UI::DibujarTexto("Fly Demonstration | observador fijo", {x, 20}, 25, WHITE);
    DrawTexturePro(textura.texture,
                   {0, 0, float(configuracion.ancho), -float(configuracion.alto)},
                   {x, y, w, h}, {}, 0, WHITE);
    DrawRectangleLinesEx({x, y, w, h}, 1, LIGHTGRAY);

    if (muestras.empty()) return;
    const auto& m = muestras.back();
    const auto& e = m.evidencia;
    const float px = ancho * 0.57f;
    constexpr std::array<const char*, 5> titulos{"Diferencia temporal", "Clasificador lineal",
                                                  "Red 3 / 8 / 4", "Difuso inicial", "Difuso evolucionado"};
    const std::array<double, 5> costos{m.inferenciaUs, m.linealUs, m.redUs, m.difusoInicialUs, m.difusoUs};
    UI::DibujarTexto(titulos[static_cast<int>(metodo)], {px, y}, 23, WHITE);
    UI::DibujarTexto(TextFormat("Referencia  %s", m.referencia), {px, y + 38}, 18, LIGHTGRAY);
    UI::DibujarTexto(TextFormat("Prediccion  %s", Nombre(Prediccion(m))), {px, y + 62}, 18, SKYBLUE);
    UI::DibujarTexto(TextFormat("Visibilidad %.0f%% | t = %.2f s", 100 * m.visibilidad, m.tick * Dt),
                     {px, y + 86}, 18, WHITE);
    UI::DibujarTexto(TextFormat("Captura %.0f us | diferencia %.1f us | metodo %.1f us",
                     m.capturaUs, m.inferenciaUs, metodo == Metodo::Base ? 0.0 : costos[static_cast<int>(metodo)]),
                     {px, y + 113}, 15, LIGHTGRAY);
    UI::DibujarTexto(TextFormat("Actividad %.4f | balance %.2f | dx %.2f px", e.actividad, e.balance, e.desplazamiento),
                     {px, y + 138}, 16, WHITE);
    if (metodo == Metodo::Red || metodo == Metodo::Lineal) {
        DibujarRed(metodo == Metodo::Red ? m.red : m.lineal, px, y + 188);
    } else if (metodo == Metodo::DifusoInicial || metodo == Metodo::Difuso) {
        const bool inicial = metodo == Metodo::DifusoInicial;
        DibujarReglas(inicial ? m.difusoInicial : m.difuso, inicial ? DifusoInicial : modelos.Parametros(), px, y + 173);
    }

    const float carril = y + h + 14;
    DrawLine(int(x), int(carril), int(x + w), int(carril), DARKGRAY);
    if (e.centroAparicion >= 0) DrawCircleV({x + escala * (e.centroAparicion + 0.5f), carril}, 5, SKYBLUE);
    if (e.centroDesaparicion >= 0) DrawCircleV({x + escala * (e.centroDesaparicion + 0.5f), carril}, 5, ORANGE);
    UI::DibujarTexto("Gana luz", {x, carril + 14}, 15, SKYBLUE);
    UI::DibujarTexto("Pierde luz", {x + 110, carril + 14}, 15, ORANGE);

    const auto colorDecision = [](Decision decision) {
        switch (decision) {
            case Decision::Izquierda: return VIOLET;
            case Decision::Derecha: return GREEN;
            case Decision::Abstencion: return ORANGE;
            case Decision::SinMovimiento: return GRAY;
        }
        return GRAY;
    };
    const float lineaY = alto - 166.0f;
    const float graficaY = lineaY - 41;
    const auto coordenada = [&](const Muestra& muestra) {
        return x + w * muestra.tick / std::max(1, ticksEnsayo);
    };
    DrawLineV({x, graficaY + 15}, {x + w, graficaY + 15}, DARKGRAY);
    for (std::size_t i = 1; i < muestras.size(); ++i) {
        const auto& a = muestras[i - 1];
        const auto& b = muestras[i];
        const auto alturaActividad = [&](const Muestra& muestra) {
            return graficaY + 30 - 30 * std::min(1.0f, muestra.evidencia.actividad / 0.015f);
        };
        const auto alturaDx = [&](const Muestra& muestra) {
            return graficaY + 15 - 15 * std::clamp(muestra.evidencia.desplazamiento / 14.0f, -1.0f, 1.0f);
        };
        DrawLineV({coordenada(a), alturaActividad(a)}, {coordenada(b), alturaActividad(b)}, SKYBLUE);
        DrawLineV({coordenada(a), alturaDx(a)}, {coordenada(b), alturaDx(b)}, GOLD);
    }
    UI::DibujarTexto("Actividad", {px, graficaY}, 14, SKYBLUE);
    UI::DibujarTexto("Dx", {px + 105, graficaY}, 14, GOLD);
    for (const auto& muestra : muestras) {
        const int punto = int(coordenada(muestra));
        const std::string_view ref = muestra.referencia;
        const auto referencia = ref == "izquierda" ? Decision::Izquierda : ref == "derecha" ? Decision::Derecha :
                                ref == "ambigua" ? Decision::Abstencion : Decision::SinMovimiento;
        DrawRectangle(punto, int(lineaY), 3, 7, ColorLerp(ORANGE, SKYBLUE, muestra.visibilidad));
        DrawRectangle(punto, int(lineaY + 10), 3, 7, colorDecision(referencia));
        DrawRectangle(punto, int(lineaY + 20), 3, 7, colorDecision(Prediccion(muestra)));
    }
    UI::DibujarTexto("Visibilidad / referencia / prediccion", {px, lineaY}, 15, LIGHTGRAY);
    UI::DibujarTexto(tick >= ticksEnsayo ? "Completo" : pausado ? "Pausado" : "En curso",
                     {px, lineaY + 25}, 16, WHITE);
    UI::DibujarTexto(TextFormat("Proximo: pared %s | velocidad %.0f | contraste %d | inicio %+.0f | semilla %d",
                     ajustesSiguientes.oclusion ? "si" : "no", ajustesSiguientes.velocidad,
                     ajustesSiguientes.contraste, ajustesSiguientes.posicionInicial, ajustesSiguientes.semilla),
                     {x, alto - 126.0f}, 16, WHITE);
    UI::DibujarTexto("1 Izq  2 Der  3 Inmovil  4 Vacio  5 Manual (WASD)  |  O Pared  V Vel.  C Contraste  I Inicio  G Semilla",
                     {x, alto - 98.0f}, 15, LIGHTGRAY);
    UI::DibujarTexto("Tab/Shift Natural/Retro  |  M Metodo  |  Espacio Pausa  . Muestra  R Repetir  E Exportar  Esc Salir",
                     {x, alto - 73.0f}, 15, LIGHTGRAY);
    if (!estado.empty()) UI::DibujarTexto(estado.c_str(), {x, alto - 45.0f}, 15, WHITE);
}

}
