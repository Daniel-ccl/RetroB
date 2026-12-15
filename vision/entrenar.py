import argparse
import csv
import json
from pathlib import Path

import numpy as np
from sklearn.linear_model import LogisticRegression
from sklearn.metrics import confusion_matrix
from sklearn.neural_network import MLPClassifier
from sklearn.preprocessing import StandardScaler


CLASES = ("izquierda", "derecha", "sin_movimiento_visible", "abstencion")
INICIAL = np.array([0.00015, 0.003, 0.25, 0.8, 0.01, 0.09, 0.55])
MINIMOS = np.array([0.00002, 0.00025, 0.05, 0.45, 0.003, 0.04, 0.51])
MAXIMOS = np.array([0.0018, 0.006, 0.6, 1.0, 0.045, 0.18, 0.95])
COSTOS = dict(falsa=4.0, incorrecta=5.0, omision=2.0, demora_por_s=1.0)


def leer_lote(raiz):
    ensayos = {"entrenamiento": [], "validacion": [], "prueba": []}
    claves = set()
    for archivo in sorted(raiz.glob("*/ensayo.csv")):
        with archivo.open(newline="") as flujo:
            filas = list(csv.DictReader(flujo))
        if not filas:
            continue
        meta = filas[0]
        if meta["completo"] != "1" or meta["estimulo"] == "manual":
            continue
        semilla = int(meta["semilla"])
        clave = tuple(meta[k] for k in ("semilla", "velocidad", "contraste", "inicio_x_config", "occlusion", "estimulo"))
        if clave in claves:
            raise ValueError(f"Ensayo repetido {clave}. Usa una exportacion de --fly-datos en una carpeta vacia.")
        claves.add(clave)
        if len(filas) * int(meta["ancho"]) * int(meta["alto"]) != archivo.with_name("clip.gray").stat().st_size:
            raise ValueError(f"Tamano de clip incorrecto: {archivo}")
        x = np.array([[float(f["actividad"]), float(f["balance"]), float(f["desplazamiento"]) / int(f["ancho"])]
                      for f in filas])
        y = np.array([CLASES.index(f["referencia"]) if f["referencia"] != "ambigua" else 3 for f in filas])
        par = np.array([int(f["tick"]) > 0 for f in filas])
        tiempos = np.array([float(f["tiempo_s"]) for f in filas])
        base = np.array([CLASES.index(f["prediccion"]) for f in filas])
        conjunto = "prueba" if float(meta["velocidad"]) == 18 else "validacion" if semilla in (7, 8, 9) else "entrenamiento"
        ensayos[conjunto].append(dict(x=x, y=y, par=par, tiempos=tiempos, base=base, meta=meta))
    if any(not grupo for grupo in ensayos.values()):
        raise ValueError("Se requieren grupos completos; genera con ./RetroB --fly-datos.")
    if len({e["meta"]["semilla"] for g in ensayos.values() for e in g}) != sum(
        len({e["meta"]["semilla"] for e in g}) for g in ensayos.values()
    ):
        raise ValueError("Hay semillas compartidas entre conjuntos.")
    return ensayos


def rampa(x, inicio, fin):
    return np.clip((x - inicio) / (fin - inicio), 0, 1)


def difuso(x, par, p):
    actividad, balance, dx = x.T
    fuerza = np.minimum.reduce([rampa(actividad, p[0], p[1]), rampa(balance, p[2], p[3]),
                                rampa(abs(dx), p[4], p[5])])
    reglas = np.column_stack([fuerza * (dx < 0), fuerza * (dx > 0), 1 - rampa(actividad, 0, p[0])])
    salida = np.column_stack([reglas, 1 - reglas.max(axis=1)])
    salida[~par] = (0, 0, 0, 1)
    pred = reglas.argmax(axis=1)
    ganador = reglas.max(axis=1)
    pred[(ganador < p[6]) | (ganador <= 0.5) | ~par] = 3
    return pred, salida


def demora(ensayo, pred):
    y, tiempos = ensayo["y"], ensayo["tiempos"]
    objetivos = np.flatnonzero(y < 2)
    if not objetivos.size:
        return None, None
    aciertos = objetivos[pred[objetivos] == y[objetivos]]
    if not aciertos.size:
        return None, float(tiempos[objetivos[-1]] - 0.5)
    latencia = float(tiempos[aciertos[0]] - 0.5)
    return latencia, latencia


def costo(g, predicciones):
    valores = []
    for ensayo, pred in zip(g, predicciones):
        y = ensayo["y"]
        par = ensayo["par"]
        falsas = (pred < 2) & (y >= 2) & par
        incorrectas = (pred < 2) & (y < 2) & (pred != y) & par
        omisiones = (pred >= 2) & (y < 2) & par
        _, demora_cobrada = demora(ensayo, pred)
        temporal = (COSTOS["falsa"] * falsas.sum() + COSTOS["incorrecta"] * incorrectas.sum()
                    + COSTOS["omision"] * omisiones.sum()) / max(1, par.sum())
        valores.append(temporal + COSTOS["demora_por_s"] * (demora_cobrada or 0))
    return float(np.mean(valores))


def geneticamente(validacion, rng):
    cortes = np.cumsum([len(e["y"]) for e in validacion])[:-1]
    x = np.concatenate([e["x"] for e in validacion])
    par = np.concatenate([e["par"] for e in validacion])

    def aptitud(p):
        return costo(validacion, np.split(difuso(x, par, p)[0], cortes))

    poblacion = rng.uniform(MINIMOS, MAXIMOS, (48, len(INICIAL)))
    poblacion[0] = INICIAL
    for generacion in range(30):
        for inicio in (0, 2, 4):
            poblacion[:, inicio + 1] = np.maximum(poblacion[:, inicio + 1], poblacion[:, inicio] * 1.1 + 1e-5)
        orden = np.argsort([aptitud(p) for p in poblacion], kind="stable")
        elite = poblacion[orden[:8]]
        if generacion == 29:
            return elite[0]
        progenitores = elite[rng.integers(len(elite), size=(40, 2))]
        mascara = rng.random((40, len(INICIAL))) < 0.5
        hijos = np.where(mascara, progenitores[:, 0], progenitores[:, 1])
        mutacion = (rng.random(hijos.shape) < 0.35) * rng.normal(0, 0.08, hijos.shape) * (MAXIMOS - MINIMOS)
        poblacion = np.vstack([elite, np.clip(hijos + mutacion, MINIMOS, MAXIMOS)])


def ajustar(g, rng):
    x = np.concatenate([e["x"][e["par"]] for e in g])
    y = np.concatenate([e["y"][e["par"]] for e in g])
    grupos = [np.flatnonzero(y == k) for k in range(len(CLASES))]
    if any(not grupo.size for grupo in grupos):
        raise ValueError("Falta una clase en entrenamiento.")
    escala = StandardScaler().fit(x)
    objetivo = max(map(len, grupos))
    indices = np.concatenate([rng.choice(g, objetivo, replace=len(g) < objetivo) for g in grupos])
    rng.shuffle(indices)
    z = escala.transform(x[indices])
    lineal = LogisticRegression(max_iter=1000).fit(z, y[indices])
    red = MLPClassifier((8,), activation="tanh", solver="lbfgs", alpha=0.01,
                        max_iter=2000, random_state=42).fit(z, y[indices])
    return escala, lineal, red


def salidas(e, escala, lineal, red, parametros):
    z = escala.transform(e["x"])
    puntaje_lineal = z @ lineal.coef_.T + lineal.intercept_
    activaciones = np.tanh(z @ red.coefs_[0] + red.intercepts_[0])
    puntaje_red = activaciones @ red.coefs_[1] + red.intercepts_[1]
    pred_lineal = np.where(e["par"], puntaje_lineal.argmax(axis=1), 3)
    pred_red = np.where(e["par"], puntaje_red.argmax(axis=1), 3)
    for a in (puntaje_lineal, activaciones, puntaje_red):
        a[~e["par"]] = 0
    pred_ini, _ = difuso(e["x"], e["par"], INICIAL)
    pred_ga, fuerzas = difuso(e["x"], e["par"], parametros)
    return (e["base"], pred_lineal, pred_red, pred_ini, pred_ga), (puntaje_lineal, activaciones, puntaje_red, fuerzas)


def metricas(g, predicciones):
    y = np.concatenate([e["y"][e["par"]] for e in g])
    p = np.concatenate([p[e["par"]] for e, p in zip(g, predicciones)])
    quietos = [p[e["par"]] for e, p in zip(g, predicciones) if e["meta"]["estimulo"] in ("inmovil", "vacio")]
    quietos = np.concatenate(quietos)
    latencias = [demora(e, p)[0] for e, p in zip(g, predicciones) if np.any(e["y"] < 2)]
    detectados = [t for t in latencias if t is not None]
    return dict(matriz=confusion_matrix(y, p, labels=range(4)).tolist(),
                exactitud=float(np.mean(y == p)),
                cobertura=float(np.mean(p != 3)),
                cobertura_direccional=float(np.mean(p[y < 2] < 2)),
                falsos_inmovil=int((quietos < 2).sum()), muestras_inmoviles=int(quietos.size),
                latencia_mediana_ms=float(np.median(detectados) * 1000) if detectados else None,
                cruces_detectados=len(detectados), cruces=len(latencias),
                costo=costo(g, predicciones))


def exportar(archivo, escala, lineal, red, difuso_ga):
    arreglos = (escala.mean_, escala.scale_, lineal.coef_, lineal.intercept_,
                red.coefs_[0].T, red.intercepts_[0], red.coefs_[1].T, red.intercepts_[1], difuso_ga)
    with archivo.open("w") as flujo:
        flujo.write("RETROB_VISION 1 8\nactividad balance dx_normalizada\n" + " ".join(CLASES) + "\n")
        for a in arreglos:
            np.savetxt(flujo, np.atleast_2d(a), fmt="%.17g")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("lote", type=Path)
    parser.add_argument("--modelo", type=Path, default=Path("vision/modelos_vision.txt"))
    parser.add_argument("--salida", type=Path, default=Path("ensayos_vision/evaluacion"))
    args = parser.parse_args()
    args.salida.mkdir(parents=True, exist_ok=True)
    lotes = leer_lote(args.lote)
    rng = np.random.default_rng(42)
    escala, lineal, red = ajustar(lotes["entrenamiento"], rng)
    parametros = geneticamente(lotes["validacion"], rng)
    exportar(args.modelo, escala, lineal, red, parametros)
    prueba = lotes["prueba"]
    resultados, paridad = zip(*(salidas(e, escala, lineal, red, parametros) for e in prueba))
    nombres = ("base", "lineal", "red", "difuso_inicial", "difuso_evolucionado")
    reporte = dict(clases=CLASES, ensayos={k: len(v) for k, v in lotes.items()},
                   velocidad_reservada=18, costos=COSTOS,
                   difuso_inicial=INICIAL.tolist(), difuso_evolucionado=parametros.tolist(),
                   prueba={n: metricas(prueba, p) for n, p in zip(nombres, zip(*resultados))})
    (args.salida / "evaluacion.json").write_text(json.dumps(reporte, indent=2) + "\n")
    with (args.salida / "paridad.txt").open("w") as flujo:
        for e, sal in zip(prueba, paridad):
            np.savetxt(flujo, np.column_stack([e["par"], e["x"], *sal]), fmt="%.17g")
    print(json.dumps(reporte, indent=2))


if __name__ == "__main__":
    main()
