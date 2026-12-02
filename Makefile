CC     = gcc
MPICC  = mpicc
CFLAGS = -std=c11 -O2 -Wall -Wextra -Wpedantic
# Open MPI define MPI_UNWEIGHTED como un puntero centinela a un arreglo de
# tamaño 0; GCC >= 11 lo reporta como falso positivo. Se silencia solo eso.
MPIFLAGS = $(CFLAGS) -Wno-stringop-overread -Wno-stringop-overflow
NP     = 4
MPIRUN = mpirun --bind-to core -np $(NP)

all: red_trafico red_trafico_mpi

red_trafico: red_trafico.c modelo.h
	$(CC) $(CFLAGS) red_trafico.c -o red_trafico

red_trafico_mpi: red_trafico_mpi.c modelo.h
	$(MPICC) $(MPIFLAGS) red_trafico_mpi.c -o red_trafico_mpi

# Ejecuciones de ejemplo (24 vehículos, semilla 101, con trazas CSV).
run-seq: red_trafico
	./red_trafico 101 24 300 1

run-mpi: red_trafico_mpi
	$(MPIRUN) ./red_trafico_mpi 101 24 300 0 1

# Comprueba que los tres esquemas MPI y la versión secuencial coinciden.
verificar: all
	bash ./verificar_equivalencia.sh

# Diseño experimental completo (cargas x semillas x esquemas).
experimentos: all
	bash ./correr_comparacion_cargas.sh

clean:
	rm -f red_trafico red_trafico_mpi *.csv *.gif *.png
