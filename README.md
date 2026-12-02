# Simulación paralela de tráfico urbano heterogéneo con MPI

Código del artículo *Simulación Paralela de Tráfico Urbano Heterogéneo con MPI
y Topologías de Grafo Distribuido*.

## Archivos

| Archivo | Contenido |
|---|---|
| `modelo.h` | Modelo compartido: red 2×2, semáforos, perfiles, reglas NaSch, generador aleatorio por contador, verificación |
| `red_trafico.c` | Versión secuencial de referencia |
| `red_trafico_mpi.c` | Versión paralela (4 procesos, topología de grafo distribuido, 3 esquemas de comunicación) |
| `verificar_equivalencia.sh` | Comprueba que la versión secuencial y los 3 esquemas MPI dan trayectorias idénticas |
| `correr_comparacion_cargas.sh` | Diseño experimental: 4 cargas × 5 semillas × 5 variantes × 3 repeticiones |
| `graficar_cargas.py` | Agrega resultados (`resumen_cargas.csv`) y genera las figuras de resultados |
| `estadisticas.py` | Aceleración, eficiencia y pruebas t de Welch |
| `visualizar_red.py` | Animación GIF y serie temporal de métricas |
| `figuras_articulo.py` | Diagramas de las Fig. 1–3 del artículo |

## Requisitos (Debian 12 / Ubuntu 24.04)

```bash
sudo apt install build-essential openmpi-bin libopenmpi-dev \
                 python3-matplotlib python3-pandas python3-numpy
```

## Uso

```bash
make                                   # compila ambas versiones
./red_trafico 101 24 300 1             # secuencial: semilla N pasos io
mpirun --bind-to core -np 4 ./red_trafico_mpi 101 24 300 0 1
#                                      semilla N pasos modo io
#   modo: 0 = colectivas de vecindad, 1 = MPI_Sendrecv, 2 = colectivas globales
#   io:   1 = reunir estado y escribir CSV en cada paso, 0 = sin E/S
make verificar                         # equivalencia secuencial/paralelo
make experimentos                      # diseño experimental completo (~2 min)
python3 estadisticas.py
```

Si la máquina tiene menos de 4 núcleos, agregue `--oversubscribe`; en ese caso
los tiempos no deben interpretarse como rendimiento paralelo.

## Salidas

- `tiempos_mpi.csv`, `tiempos_seq.csv`: una fila por ejecución con tiempos
  (máximo entre procesos), métricas de tráfico y suma de verificación.
- `resultados_mpi.csv`, `semaforos_mpi.csv`, `metricas_mpi.csv`: trazas por
  paso (solo con `io = 1`), compatibles con `visualizar_red.py`.
- `entorno.txt`: CPU, núcleos, memoria, sistema, compilador y versión de MPI.

Los archivos `tiempos_mpi.csv`, `tiempos_seq.csv`, `resumen_cargas.csv` y
`entorno.txt` incluidos en el repositorio son los datos crudos y agregados
usados en el artículo. Las figuras se regeneran con:

```bash
python3 graficar_cargas.py
python3 figuras_articulo.py
make run-mpi && python3 visualizar_red.py --csv resultados_mpi.csv \
    --semaforos semaforos_mpi.csv --metricas metricas_mpi.csv --png metricas_mpi.png
```

Nota: `correr_comparacion_cargas.sh` sobrescribe estos CSV con una nueva
medición; los tiempos variarán según la máquina.
