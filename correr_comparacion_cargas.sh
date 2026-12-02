#!/usr/bin/env bash
# Diseño experimental factorial:
#   4 cargas (12, 24, 48, 96 vehículos) x 5 semillas (101..505)
#   x {secuencial, MPI vecindad, MPI punto a punto, MPI global}
#   x 3 repeticiones de medición, 300 pasos, sin E/S (io = 0).
# Además, para el esquema de vecindad se repite con io = 1 para cuantificar
# el costo de reunir el estado y escribir trazas en cada paso.
# Las corridas se hacen en un directorio local de Linux (no en /mnt/c) para
# que la E/S no quede dominada por el sistema de archivos de Windows.
set -euo pipefail
ORIGEN="$(cd "$(dirname "$0")" && pwd)"
TRABAJO="${TRABAJO:-/tmp/red_trafico_exp}"
MPIRUN="mpirun --bind-to core -np 4"
CARGAS="12 24 48 96"
SEMILLAS="101 202 303 404 505"
REPETICIONES=3
PASOS=300

make -C "$ORIGEN" all >/dev/null
rm -rf "$TRABAJO"; mkdir -p "$TRABAJO"; cd "$TRABAJO"

# Registro del entorno de ejecución.
{
  echo "fecha: $(date -Iseconds)"
  echo "cpu: $(lscpu | sed -n 's/^Model name:[[:space:]]*//p')"
  echo "nucleos_logicos: $(nproc)"
  echo "memoria: $(free -h | awk '/^Mem:/{print $2}')"
  echo "kernel: $(uname -r)"
  echo "so: $(. /etc/os-release && echo "$PRETTY_NAME")"
  echo "gcc: $(gcc --version | head -1)"
  echo "openmpi: $(mpirun --version | head -1)"
} > entorno.txt

for rep in $(seq 1 $REPETICIONES); do
  for n in $CARGAS; do
    for s in $SEMILLAS; do
      "$ORIGEN/red_trafico" "$s" "$n" $PASOS 0 >/dev/null
      for modo in 0 1 2; do
        $MPIRUN "$ORIGEN/red_trafico_mpi" "$s" "$n" $PASOS "$modo" 0 >/dev/null
      done
      $MPIRUN "$ORIGEN/red_trafico_mpi" "$s" "$n" $PASOS 0 1 >/dev/null
    done
  done
  echo "repeticion $rep completada"
done

# Corrida de trazas para la figura de series temporales y la animación.
$MPIRUN "$ORIGEN/red_trafico_mpi" 101 24 $PASOS 0 1 >/dev/null

cp entorno.txt tiempos_mpi.csv tiempos_seq.csv resultados_mpi.csv \
   semaforos_mpi.csv metricas_mpi.csv "$ORIGEN/"
cd "$ORIGEN"
python3 graficar_cargas.py
python3 visualizar_red.py --csv resultados_mpi.csv --semaforos semaforos_mpi.csv \
        --metricas metricas_mpi.csv --png metricas_mpi.png
echo "Listo: resumen_cargas.csv, comparacion_cargas.png, tiempos_por_esquema.png, metricas_mpi.png"
