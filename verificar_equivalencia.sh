#!/usr/bin/env bash
# Verifica que la versión secuencial y los tres esquemas de comunicación MPI
# producen exactamente la misma trayectoria (misma suma de verificación y
# mismos archivos de trazas) para varias cargas y semillas.
set -euo pipefail
cd "$(dirname "$0")"
MPIRUN="mpirun --bind-to core -np 4"
DIR=$(mktemp -d)
fallos=0; pruebas=0

for n in 12 24 48 96; do
  for s in 101 202 303 404 505; do
    ref=$(./red_trafico "$s" "$n" 300 0 | sed -n 's/.*checksum=\([0-9a-f]*\).*/\1/p')
    for modo in 0 1 2; do
      cs=$($MPIRUN ./red_trafico_mpi "$s" "$n" 300 "$modo" 0 \
           | sed -n 's/.*checksum=\([0-9a-f]*\).*/\1/p')
      pruebas=$((pruebas + 1))
      if [ "$cs" != "$ref" ]; then
        echo "DIFERENCIA N=$n semilla=$s modo=$modo: $cs != $ref"
        fallos=$((fallos + 1))
      fi
    done
  done
done

# Comparación de trazas completas (posiciones y velocidades por paso).
( cd "$DIR" && "$OLDPWD/red_trafico" 101 24 300 1 >/dev/null \
            && $MPIRUN "$OLDPWD/red_trafico_mpi" 101 24 300 0 1 >/dev/null \
            && cmp resultados.csv resultados_mpi.csv \
            && cmp metricas.csv metricas_mpi.csv \
            && cmp semaforos.csv semaforos_mpi.csv ) \
  && echo "Trazas CSV secuencial y MPI: identicas" \
  || { echo "Trazas CSV: DIFERENTES"; fallos=$((fallos + 1)); }

rm -f tiempos_mpi.csv tiempos_seq.csv; rm -rf "$DIR"
echo "Comparaciones de suma de verificacion: $pruebas, fallos: $fallos"
[ "$fallos" -eq 0 ]
