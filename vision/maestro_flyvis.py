import argparse
from concurrent.futures import ProcessPoolExecutor
import csv
import hashlib
from multiprocessing import get_context
import json
from pathlib import Path
import time

from flyvis import NetworkView
from flyvis.datasets.rendering import BoxEye
import numpy as np
from sklearn.linear_model import LogisticRegression
from sklearn.neural_network import MLPRegressor
from sklearn.preprocessing import StandardScaler
import torch

from entrenar import CLASES, ajustar, exportar, geneticamente, leer_lote, metricas, salidas


TIPOS = ("T4a", "T4b", "T4c")
DT = 1.0 / 60


def inicializar(checkpoint, hilos):
    global red, ojo, estado, indices
    torch.set_num_threads(hilos)
    red = NetworkView(checkpoint).init_network()
    ojo = BoxEye()
    indices = [torch.tensor(red.connectome.nodes.layer_index[tipo][:], dtype=torch.long) for tipo in TIPOS]
    with torch.no_grad():
        estado = red.steady_state(1.0, DT, 1)


@torch.no_grad()
def simular(tarea):
    archivo, ancho, alto, paso = tarea
    imagenes = np.fromfile(archivo, dtype=np.uint8).reshape(1, -1, alto, ancho)
    luminancia = torch.from_numpy(imagenes).to(torch.float32) / 255.0
    estimulo = ojo(luminancia)
    inicial = red.fade_in_state(0.4, DT, estimulo[:, :1, 0, :], state=estado)
    secuencia = torch.repeat_interleave(estimulo, paso, dim=1)[:, : (luminancia.shape[1] - 1) * paso + 1]
    actividad = red.simulate(secuencia, DT, initial_state=inicial)
    muestras = actividad[0, ::paso]
    t4 = torch.stack([muestras[:, indice].mean(dim=1) for indice in indices], dim=1).cpu().numpy()
    if t4.shape != (luminancia.shape[1], len(TIPOS)) or not np.isfinite(t4).all():
        raise ValueError(f"Actividad T4 no válida para {archivo}")
    return t4 - t4[0]


def preparar_tareas(lote, lotes, cache):
    tareas = {}
    asignaciones = []
    for ensayos in lotes.values():
        for ensayo in ensayos:
            meta = ensayo["meta"]
            dimensiones = tuple(int(meta[k]) for k in ("ancho", "alto", "paso_ticks"))
            clip = lote / meta["id_ensayo"] / "clip.gray"
            sello = hashlib.sha256(clip.read_bytes() + str(dimensiones).encode()).hexdigest()
            destino = cache / f"{sello}.npy"
            asignaciones.append((ensayo, destino))
            if not destino.exists():
                tareas.setdefault(destino, (clip, *dimensiones))
    return tareas, asignaciones


def guardar(tareas, resultados):
    for i, (destino, actividad) in enumerate(zip(tareas, resultados), start=1):
        temporal = destino.with_suffix(".tmp")
        with temporal.open("wb") as flujo:
            np.save(flujo, actividad)
        temporal.replace(destino)
        if i % 10 == 0 or i == len(tareas):
            print(f"FlyVis {i}/{len(tareas)} clips nuevos", flush=True)


def extraer(lote, lotes, checkpoint, cache, hilos, trabajadores):
    tareas, asignaciones = preparar_tareas(lote, lotes, cache)
    inicio = time.perf_counter()
    if tareas and trabajadores > 1:
        with ProcessPoolExecutor(trabajadores, mp_context=get_context("spawn"),
                                 initializer=inicializar, initargs=(checkpoint, hilos)) as pool:
            guardar(tareas, pool.map(simular, tareas.values()))
    elif tareas:
        inicializar(checkpoint, hilos)
        guardar(tareas, map(simular, tareas.values()))
    for ensayo, archivo in asignaciones:
        ensayo["t4"] = np.load(archivo)
        if ensayo["t4"].shape != (len(ensayo["y"]), len(TIPOS)) or not np.isfinite(ensayo["t4"]).all():
            raise ValueError(f"Cache incompatible: {archivo}")
    print(f"{len(asignaciones)} ensayos con T4, {time.perf_counter() - inicio:.1f} s", flush=True)


def comparar(lotes, destino):
    grupo = lotes["entrenamiento"]
    pares = np.concatenate([e["par"] for e in grupo])
    t4 = np.concatenate([e["t4"] for e in grupo])[pares]
    x = np.concatenate([e["x"] for e in grupo])[pares]
    y = np.concatenate([e["y"] for e in grupo])[pares]

    escala_t4 = StandardScaler().fit(t4)
    maestro = LogisticRegression(class_weight="balanced", max_iter=1000).fit(escala_t4.transform(t4), y)
    logits = maestro.decision_function(escala_t4.transform(t4))
    logits -= logits.mean(axis=1, keepdims=True)
    rng = np.random.default_rng(42)
    escala_x, lineal, red_directa = ajustar(grupo, rng)
    parametros = geneticamente(lotes["validacion"], rng)
    estudiante = MLPRegressor(hidden_layer_sizes=(8,), activation="tanh", solver="lbfgs", alpha=0.01,
                              max_iter=2000, random_state=42).fit(escala_x.transform(x), logits)

    exportar(destino / "modelos_vision_flyvis.txt", escala_x, lineal, estudiante, parametros)
    prueba = lotes["prueba"]
    metodos = {"t4_maestro": [], "red_destilada": [], "red_directa": []}
    for ensayo in prueba:
        entradas = escala_x.transform(ensayo["x"])
        clasificaciones = (maestro.predict(escala_t4.transform(ensayo["t4"])),
                            estudiante.predict(entradas).argmax(axis=1),
                            red_directa.predict(entradas))
        for resultados, prediccion in zip(metodos.values(), clasificaciones):
            resultados.append(np.where(ensayo["par"], prediccion, 3))
    with (destino / "paridad_flyvis.txt").open("w") as flujo:
        for ensayo in prueba:
            _, esperado = salidas(ensayo, escala_x, lineal, estudiante, parametros)
            np.savetxt(flujo, np.column_stack([ensayo["par"], ensayo["x"], *esperado]), fmt="%.17g")
    return {nombre: metricas(prueba, p) for nombre, p in metodos.items()}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("lote", type=Path)
    parser.add_argument("checkpoint", type=Path)
    parser.add_argument("--salida", type=Path, default=Path("ensayos_vision/flyvis"))
    parser.add_argument("--hilos", type=int, default=1)
    parser.add_argument("--trabajadores", type=int, default=1)
    args = parser.parse_args()
    huella = hashlib.sha256((args.checkpoint / "best_chkpt").read_bytes()).hexdigest()[:16]
    cache = args.salida / f"cache_t4_{huella}"
    cache.mkdir(parents=True, exist_ok=True)
    lotes = leer_lote(args.lote)
    extraer(args.lote, lotes, args.checkpoint, cache, args.hilos, args.trabajadores)
    with (args.salida / "actividad_t4.csv").open("w", newline="") as flujo:
        salida = csv.writer(flujo)
        campos = ("id_ensayo", "estimulo", "semilla", "velocidad", "contraste", "occlusion", "inicio_x_config")
        salida.writerow(["conjunto", *campos, "tiempo_s", "referencia", *TIPOS])
        for grupo, ensayos in lotes.items():
            for ensayo in ensayos:
                configuracion = [ensayo["meta"][campo] for campo in campos]
                for t, y, fila in zip(ensayo["tiempos"], ensayo["y"], ensayo["t4"]):
                    salida.writerow([grupo, *configuracion, t, CLASES[y], *fila])
    reporte = dict(checkpoint="/".join(args.checkpoint.parts[-3:]), tipos=TIPOS, dt=DT, comparacion=comparar(lotes, args.salida))
    (args.salida / "comparacion_flyvis.json").write_text(json.dumps(reporte, indent=2) + "\n")
    print(json.dumps(reporte, indent=2))


if __name__ == "__main__":
    main()
