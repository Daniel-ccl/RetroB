# Fly Demonstration

Fly Demonstration usa el selector de niveles de RetroB. En **Natural**, una cámara en perspectiva sigue al avión. En **Retro**, el panel muestra lo que recibe el observador fijo, junto con las señales de movimiento y la decisión del método activo. Las dos cámaras siguen el mismo ensayo. El sensor observa una silueta procedural del avión y una escena monocroma simplificada. En Natural se muestra el modelo 3D de RetroB.

## Demostración

Desde la raíz de RetroB, compila los dos ejecutables y abre el juego.

```bash
cmake -S . -B build
cmake --build build --target RetroB EditorNiveles -j2
./RetroB
```

Entra a **Levels → Fly Demonstration**. El primer cruce hacia la derecha comienza automáticamente. Activa Retro para ver la imagen, la referencia y la predicción. Ejecuta un cruce con la pared activada para observar la desaparición parcial y total de la silueta.

| Control | Acción |
|---|---|
| Tab o Shift izquierdo | Cambiar entre Natural y Retro |
| 1 / 2 | Iniciar un cruce hacia la izquierda o derecha |
| 3 / 4 | Avión inmóvil o campo vacío |
| 5, luego WASD | Vuelo manual |
| O / V / C / I / G | Cambiar oclusión, velocidad, contraste, posición inicial o semilla para el próximo ensayo |
| Espacio / punto | Pausar o avanzar hasta la siguiente muestra |
| R / E | Repetir pausado o exportar lo capturado |
| M | Cambiar entre referencia por píxeles, lineal, red, difuso inicial y difuso evolucionado |
| Esc | Volver al selector |

Los ensayos completos se exportan automáticamente. Para generar los cinco clips básicos o abrir una grabación desde el disco se pueden usar estos comandos.

```bash
./RetroB --fly-demo-lote ensayos_vision/demo
./RetroB --fly-repetir ensayos_vision/demo/<id_ensayo>/repeticion.txt
```

La repetición arranca pausada en Retro. Usa punto para avanzar una muestra, o Espacio para reproducir. El lote usa los mismos renders y etiquetado que el nivel. Usa los controles de vuelo durante el ensayo manual para capturar y reproducir una trayectoria propia.

## Imágenes y etiquetas

La línea `VISION` de `Levels_editor/levels/fly_demonstration.lvl` fija la resolución y el paso de muestreo. Los valores iniciales son 96 × 54 y una muestra cada cinco ticks. La simulación corre a 60 ticks/s y el observador toma 12 muestras/s. Los cruces automáticos arrancan después de 0.5 s. La semilla añade un desplazamiento reproducible a la posición inicial. La pared es un oclusor, así que el avión puede atravesar la zona de vuelo sin colisionar con ella.

Cada carpeta de ensayo contiene `clip.gray` con bytes de luminancia en orden por filas, de arriba abajo. La fila $i$ de `ensayo.csv` corresponde a la imagen $i$. El CSV registra tiempos de simulación, configuración, referencia, visibilidad, evidencia, decisiones y costos. Las capturas parciales se marcan con `completo=0`. `mandos.csv` registra los botones del vuelo manual por tick y `repeticion.txt` guarda la configuración y los mandos necesarios para reproducir el clip. En el ensayo vacío, la columna `presente` indica que el centro proyectado es el de una posición de referencia sin un avión renderizado.

El sensor sólo recibe los píxeles de la cámara fija antes de dibujar el HUD. Una pasada de referencia dibuja la silueta blanca para contar los píxeles dentro del encuadre. Otra pasada, cuando hay pared, cuenta los píxeles de la misma silueta que siguen visibles. El cociente mide la fracción visible de la silueta dentro del encuadre. La captura y las máscaras se cronometran por separado.

La referencia usa el signo del desplazamiento del centro proyectado sobre el eje horizontal de la imagen. Una pareja con visibilidad de al menos 25 % en ambas muestras y desplazamiento horizontal de al menos 0.15 px se etiqueta como izquierda o derecha. Por debajo de 0.15 px con visibilidad suficiente, o con cero píxeles visibles en ambas muestras, la etiqueta es `sin_movimiento_visible`. En las transiciones con visibilidad insuficiente y en la primera muestra, la referencia es `ambigua`. Una abstención indica evidencia insuficiente para una decisión del método.

## Modelos

Para cada par de imágenes, el sensor acumula las diferencias positivas y negativas de luminancia de magnitud al menos 6. Las tres entradas compartidas son la suma absoluta de cambios dividida por $255WH$, el doble de la menor de las dos masas dividido por su suma y la separación horizontal entre sus centroides dividida por el ancho $W$. El centro de cada masa se pondera por el cambio de luminancia. La separación queda en cero cuando falta uno de los dos centroides. Una pareja sin cambios por encima del umbral produce las tres características en cero.

- **Referencia por píxeles.** Si ambas masas llegan a 48, el balance llega a 0.35 y los centroides están separados por al menos un píxel, usa el signo de su separación. Una pareja sin cambios produce `sin_movimiento_visible`. En los demás casos se abstiene.
- **Clasificador lineal y red.** Estandarizan las tres entradas con la media y la desviación ajustadas en entrenamiento. El lineal calcula cuatro puntajes afines. La red calcula ocho activaciones `tanh` en la capa oculta y cuatro puntajes afines en la salida. La decisión usa el mayor puntaje. En Retro, el diagrama muestra las entradas estandarizadas, las activaciones y los puntajes de salida.
- **Lógica difusa.** Tres rampas indican si hay movimiento, si las masas están equilibradas y si su separación es suficiente. La fuerza de izquierda o derecha es el mínimo de esas tres pertenencias en la dirección del signo observado. La fuerza de inmovilidad decrece desde uno hasta cero al acercarse a la cota inferior de actividad. La fuerza de abstención es el complemento de la mayor fuerza anterior. Sólo se emite una decisión si supera ese complemento y alcanza el umbral de salida. El panel muestra las cotas de las rampas, las pertenencias y las cuatro fuerzas.

Todos los métodos se abstienen en la primera muestra. El lineal y la red aprenden la clase de abstención a partir de las parejas con referencia ambigua. `modelos_vision.txt` contiene la versión, el orden de entradas y salidas, la normalización, matrices por neurona de destino, sesgos y parámetros difusos. RetroB lee estos valores e infiere en C++. Las salidas se comparan con Python con tolerancia absoluta de $10^{-6}$.

## Entrenamiento y evaluación

Los 96 ensayos se dividen por semilla en 48 de entrenamiento, 24 de validación y 24 de prueba. Cada grupo conserva clips completos. La velocidad de 18 unidades/s se reserva para prueba. Se generan cruces en ambos sentidos y escenas inmóviles o vacías con contrastes de 24, 64 y 164 niveles y con pared o sin ella.

El algoritmo genético usa validación con una población de 48, 30 generaciones, elitismo, cruza uniforme y mutación. El costo por ensayo es

```text
(4 * falsas detecciones + 5 * direcciones incorrectas + 2 * omisiones)
    / pares de imágenes
    + 1 * latencia en segundos
```

Una dirección durante inmovilidad o una referencia ambigua cuenta como falsa detección. Una salida de inmovilidad o abstención durante movimiento con dirección de referencia cuenta como omisión. La latencia corre desde el inicio programado del cruce hasta el primer acierto. Si no hay acierto se cobra hasta la última muestra con dirección de referencia. Las matrices y las coberturas excluyen la muestra inicial sin pareja. Las métricas de latencia reportan cruces detectados y mediana entre ellos.

```bash
./RetroB --fly-datos ensayos_vision/datos
OPENBLAS_NUM_THREADS=1 python3 vision/entrenar.py ensayos_vision/datos
./RetroB --fly-paridad ensayos_vision/evaluacion/paridad.txt
```

Para entrenar se necesitan NumPy y scikit-learn. Genera el lote en una carpeta vacía para que la comprobación de duplicados conserve una corrida por condición y semilla. La evaluación detallada queda en `ensayos_vision/evaluacion/evaluacion.json`.

## Variante con maestro FlyVis

La evaluación usa FlyVis 1.2.0 con el modelo preentrenado `flow/0000/000`. `BoxEye` reescala cada imagen, aplica su promedio espacial y muestrea 721 receptores hexagonales. Se normaliza la luminancia a $[0,1]$. Cada imagen se sostiene hasta recibir la siguiente y FlyVis integra a 60 Hz. Después se vuelve a muestrear en los ticks del clip. Para cada tipo T4a, T4b y T4c se resta la media espacial de su primera muestra a la serie de medias espaciales del ensayo.

Un clasificador lineal calibra cuatro salidas sobre estas tres trazas. La red destilada tiene arquitectura 3–8–4 y aprende a aproximar los puntajes centrados de ese maestro a partir de las tres características de diferencia temporal. La red directa usa la misma arquitectura y las etiquetas de referencia. Las dos se evalúan en los mismos ensayos reservados. El decoder de dos direcciones del proyecto FlyMotion usa sus propias trazas de referencia. La integración de ese decoder queda pendiente de confirmar su preprocesamiento y pesos exactos.

Con el entorno de FlyVis y sus checkpoints preentrenados instalados, se puede repetir la comparación fuera del juego. La extracción usa un trabajador por defecto para limitar el consumo de memoria.

```bash
OPENBLAS_NUM_THREADS=1 python3 vision/maestro_flyvis.py ensayos_vision/datos /ruta/results/flow/0000/000
./RetroB --fly-paridad ensayos_vision/flyvis/paridad_flyvis.txt ensayos_vision/flyvis/modelos_vision_flyvis.txt
```

La salida incluye las trazas por ensayo, el informe, los pesos de la red destilada y su paridad. El laboratorio carga por defecto el archivo con la red entrenada con etiquetas del juego.
