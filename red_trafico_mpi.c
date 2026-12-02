/*
 * red_trafico_mpi.c
 * Simulación paralela de tráfico urbano heterogéneo sobre una red 2x2
 * con MPI y topología de grafo distribuido (un proceso por intersección).
 *
 * Uso:
 *   mpirun -np 4 ./red_trafico_mpi [semilla] [vehiculos] [pasos] [modo] [io]
 *     semilla   : entero sin signo (por defecto 12345)
 *     vehiculos : número de vehículos N (por defecto 24)
 *     pasos     : pasos de simulación (por defecto 300)
 *     modo      : esquema de comunicación
 *                 0 = colectivas de vecindad MPI-3 sobre el grafo (defecto)
 *                 1 = punto a punto MPI_Sendrecv sobre el grafo
 *                 2 = colectivas globales sobre MPI_COMM_WORLD (línea base)
 *     io        : 1 = reunir estado y escribir CSV en cada paso; 0 = sin E/S
 *
 * Al terminar, el rango 0 añade una fila a tiempos_mpi.csv con los tiempos
 * (máximo entre procesos), las métricas de tráfico y la suma de
 * verificación de la trayectoria completa.
 */
#include <mpi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "modelo.h"

#define NUM_VECINOS     2   /* cada intersección tiene 2 vecinas */
#define ETQ_OCUPACION   5   /* etiquetas del modo punto a punto  */
#define ETQ_CONTEOS    10
#define ETQ_VEHICULOS  20

enum { MODO_VECINDAD = 0, MODO_PUNTO_A_PUNTO = 1, MODO_GLOBAL = 2 };

/* Lista de adyacencia de la red: vecinos de cada intersección. */
static const int vecinos[NUM_NODOS][NUM_VECINOS] = {
    {1, 2},  /* A */
    {0, 3},  /* B */
    {0, 3},  /* C */
    {1, 2}   /* D */
};

static MPI_Datatype tipo_vehiculo;   /* tipo derivado: 5 enteros */

static void abortar(const char *mensaje) {
    fprintf(stderr, "Error: %s\n", mensaje);
    MPI_Abort(MPI_COMM_WORLD, EXIT_FAILURE);
}

/* ---------------------------------------------------------------------- */
/* Fase 1: intercambio de la ocupación de las celdas de entrada.           */
/* Cada proceso conoce la celda 0 de sus propios tramos y la de los tramos */
/* de sus vecinos, que es la única información remota que necesita.       */
/* ---------------------------------------------------------------------- */
static unsigned intercambiar_ocupacion(int modo, MPI_Comm grafo,
                                       const int destinos[],
                                       unsigned propia) {
    unsigned recibida[NUM_VECINOS] = {0, 0};
    unsigned total = propia;

    if (modo == MODO_VECINDAD) {
        MPI_Neighbor_allgather(&propia, 1, MPI_UNSIGNED,
                               recibida, 1, MPI_UNSIGNED, grafo);
    } else if (modo == MODO_PUNTO_A_PUNTO) {
        for (int k = 0; k < NUM_VECINOS; k++)
            MPI_Sendrecv(&propia, 1, MPI_UNSIGNED, destinos[k], ETQ_OCUPACION,
                         &recibida[k], 1, MPI_UNSIGNED, destinos[k],
                         ETQ_OCUPACION, grafo, MPI_STATUS_IGNORE);
    } else {
        MPI_Allreduce(&propia, &total, 1, MPI_UNSIGNED, MPI_BOR,
                      MPI_COMM_WORLD);
        return total;
    }
    for (int k = 0; k < NUM_VECINOS; k++) total |= recibida[k];
    return total;
}

/* ---------------------------------------------------------------------- */
/* Fase 3: transferencia de los vehículos que cruzan una intersección.     */
/* envio[] está ordenado por vecino destino y conteos_envio[k] indica      */
/* cuántos van al k-ésimo vecino. Devuelve cuántos vehículos se recibieron.*/
/* ---------------------------------------------------------------------- */
static int intercambiar_vehiculos(int modo, MPI_Comm grafo, int procesos,
                                  const int destinos[],
                                  const Vehiculo envio[],
                                  const int conteos_envio[],
                                  Vehiculo recepcion[], int capacidad) {
    int conteos_recepcion[NUM_VECINOS] = {0, 0};
    int desp_envio[NUM_VECINOS], desp_recepcion[NUM_VECINOS];
    int total = 0;

    desp_envio[0] = 0;
    for (int k = 1; k < NUM_VECINOS; k++)
        desp_envio[k] = desp_envio[k - 1] + conteos_envio[k - 1];

    if (modo == MODO_GLOBAL) {
        /* Línea base: se usan arreglos de tamaño P y colectivas globales. */
        int ce[NUM_NODOS] = {0}, cr[NUM_NODOS] = {0};
        int de[NUM_NODOS] = {0}, dr[NUM_NODOS] = {0};
        for (int k = 0; k < NUM_VECINOS; k++) {
            ce[destinos[k]] = conteos_envio[k];
            de[destinos[k]] = desp_envio[k];
        }
        MPI_Alltoall(ce, 1, MPI_INT, cr, 1, MPI_INT, MPI_COMM_WORLD);
        for (int r = 0; r < procesos; r++) { dr[r] = total; total += cr[r]; }
        if (total > capacidad) abortar("capacidad de recepcion excedida");
        MPI_Alltoallv(envio, ce, de, tipo_vehiculo,
                      recepcion, cr, dr, tipo_vehiculo, MPI_COMM_WORLD);
        return total;
    }

    /* (a) Intercambio de conteos con los vecinos. */
    if (modo == MODO_VECINDAD) {
        MPI_Neighbor_alltoall(conteos_envio, 1, MPI_INT,
                              conteos_recepcion, 1, MPI_INT, grafo);
    } else {
        for (int k = 0; k < NUM_VECINOS; k++)
            MPI_Sendrecv(&conteos_envio[k], 1, MPI_INT, destinos[k],
                         ETQ_CONTEOS, &conteos_recepcion[k], 1, MPI_INT,
                         destinos[k], ETQ_CONTEOS, grafo, MPI_STATUS_IGNORE);
    }

    for (int k = 0; k < NUM_VECINOS; k++) {
        desp_recepcion[k] = total;
        total += conteos_recepcion[k];
    }
    if (total > capacidad) abortar("capacidad de recepcion excedida");

    /* (b) Transferencia de los vehículos con el tipo derivado. */
    if (modo == MODO_VECINDAD) {
        MPI_Neighbor_alltoallv(envio, conteos_envio, desp_envio,
                               tipo_vehiculo, recepcion, conteos_recepcion,
                               desp_recepcion, tipo_vehiculo, grafo);
    } else {
        for (int k = 0; k < NUM_VECINOS; k++)
            MPI_Sendrecv(envio + desp_envio[k], conteos_envio[k],
                         tipo_vehiculo, destinos[k], ETQ_VEHICULOS,
                         recepcion + desp_recepcion[k], conteos_recepcion[k],
                         tipo_vehiculo, destinos[k], ETQ_VEHICULOS,
                         grafo, MPI_STATUS_IGNORE);
    }
    return total;
}

/* ---------------------------------------------------------------------- */
/* Reparto inicial: el rango 0 genera los vehículos, los agrupa por nodo   */
/* propietario (origen del tramo) y los distribuye con Scatter/Scatterv.   */
/* ---------------------------------------------------------------------- */
static int distribuir_vehiculos(int rango, uint64_t semilla, int n,
                                Vehiculo local[]) {
    int conteos[NUM_NODOS] = {0}, desp[NUM_NODOS] = {0};
    int cantidad_local = 0;
    Vehiculo *agrupados = NULL;

    if (rango == 0) {
        Vehiculo *iniciales = malloc((size_t)n * sizeof(Vehiculo));
        agrupados = malloc((size_t)n * sizeof(Vehiculo));
        if (!iniciales || !agrupados) abortar("memoria insuficiente");
        if (generar_vehiculos(semilla, n, iniciales) != 0)
            abortar("numero de vehiculos fuera de rango");

        for (int i = 0; i < n; i++) conteos[aristas[iniciales[i].arista].origen]++;
        for (int r = 1; r < NUM_NODOS; r++) desp[r] = desp[r - 1] + conteos[r - 1];

        int cursor[NUM_NODOS];
        memcpy(cursor, desp, sizeof(cursor));
        for (int i = 0; i < n; i++) {
            int dueno = aristas[iniciales[i].arista].origen;
            agrupados[cursor[dueno]++] = iniciales[i];
        }
        free(iniciales);
    }

    MPI_Scatter(conteos, 1, MPI_INT, &cantidad_local, 1, MPI_INT,
                0, MPI_COMM_WORLD);
    MPI_Scatterv(agrupados, conteos, desp, tipo_vehiculo,
                 local, cantidad_local, tipo_vehiculo, 0, MPI_COMM_WORLD);
    free(agrupados);
    return cantidad_local;
}

/* ---------------------------------------------------------------------- */
/* Reunión del estado global en el rango 0 (solo cuando io = 1).           */
/* ---------------------------------------------------------------------- */
static int comparar_id(const void *a, const void *b) {
    return ((const Vehiculo *)a)->id - ((const Vehiculo *)b)->id;
}

static int reunir_estado(int rango, const Vehiculo local[], int cantidad,
                         Vehiculo todos[]) {
    int conteos[NUM_NODOS] = {0}, desp[NUM_NODOS] = {0}, total = 0;
    MPI_Gather(&cantidad, 1, MPI_INT, conteos, 1, MPI_INT, 0, MPI_COMM_WORLD);
    if (rango == 0)
        for (int r = 0; r < NUM_NODOS; r++) { desp[r] = total; total += conteos[r]; }
    MPI_Gatherv(local, cantidad, tipo_vehiculo, todos, conteos, desp,
                tipo_vehiculo, 0, MPI_COMM_WORLD);
    if (rango == 0) qsort(todos, (size_t)total, sizeof(Vehiculo), comparar_id);
    return total;
}

static void escribir_paso(FILE *fv, FILE *fs, FILE *fm, int paso,
                          const Vehiculo todos[], int n) {
    long long suma = 0;
    int detenidos = 0, cola = 0;
    for (int i = 0; i < n; i++) {
        const Arista *a = &aristas[todos[i].arista];
        fprintf(fv, "%d,%d,%d,%d,%d,%d,%d,%d\n", paso, todos[i].id,
                todos[i].arista, a->origen, a->destino, todos[i].posicion,
                todos[i].velocidad, todos[i].perfil);
        suma += todos[i].velocidad;
        if (todos[i].velocidad == 0) detenidos++;
        if (distancia_adelante(todos, n, i) <= UMBRAL_COLA) cola++;
    }
    for (int nodo = 0; nodo < NUM_NODOS; nodo++) {
        int h = semaforo_verde(nodo, paso, 0);
        fprintf(fs, "%d,%s,%s,%s\n", paso, NOMBRES_NODOS[nodo],
                h ? "VERDE" : "ROJO", h ? "ROJO" : "VERDE");
    }
    fprintf(fm, "%d,%.4f,%d,%d\n", paso, n ? (double)suma / n : 0.0,
            detenidos, cola);
}

/* ---------------------------------------------------------------------- */
int main(int argc, char **argv) {
    MPI_Init(&argc, &argv);

    int rango, procesos;
    MPI_Comm_rank(MPI_COMM_WORLD, &rango);
    MPI_Comm_size(MPI_COMM_WORLD, &procesos);
    if (procesos != NUM_NODOS) {
        if (rango == 0)
            fprintf(stderr, "Ejecute exactamente %d procesos MPI.\n", NUM_NODOS);
        MPI_Finalize();
        return EXIT_FAILURE;
    }

    /* --- Parámetros de línea de comandos ------------------------------ */
    uint64_t semilla = (argc > 1) ? strtoull(argv[1], NULL, 10) : 12345ULL;
    int n     = (argc > 2) ? atoi(argv[2]) : 24;
    int pasos = (argc > 3) ? atoi(argv[3]) : PASOS_DEFECTO;
    int modo  = (argc > 4) ? atoi(argv[4]) : MODO_VECINDAD;
    int io    = (argc > 5) ? atoi(argv[5]) : 0;
    if (n < 1 || n > NUM_ARISTAS * (LONGITUD_TRAMO - 2) ||
        pasos <= CALENTAMIENTO || modo < 0 || modo > 2)
        abortar("parametros invalidos");
    if (inicializar_rutas() != 0) abortar("existe un nodo sin salida");

    /* --- Tipo derivado para Vehiculo (5 enteros contiguos) ------------- */
    MPI_Type_contiguous((int)(sizeof(Vehiculo) / sizeof(int)), MPI_INT,
                        &tipo_vehiculo);
    MPI_Type_commit(&tipo_vehiculo);

    /* --- Topología de grafo distribuido -------------------------------- */
    MPI_Comm grafo;
    MPI_Dist_graph_create_adjacent(MPI_COMM_WORLD,
                                   NUM_VECINOS, vecinos[rango], MPI_UNWEIGHTED,
                                   NUM_VECINOS, vecinos[rango], MPI_UNWEIGHTED,
                                   MPI_INFO_NULL, 0 /* reorder */, &grafo);

    int indegree, outdegree, ponderado, rango_grafo;
    MPI_Dist_graph_neighbors_count(grafo, &indegree, &outdegree, &ponderado);
    int fuentes[NUM_VECINOS], destinos[NUM_VECINOS];
    MPI_Dist_graph_neighbors(grafo, NUM_VECINOS, fuentes, MPI_UNWEIGHTED,
                             NUM_VECINOS, destinos, MPI_UNWEIGHTED);
    MPI_Comm_rank(grafo, &rango_grafo);
    if (indegree != NUM_VECINOS || outdegree != NUM_VECINOS ||
        rango_grafo != rango)
        abortar("topologia inconsistente");
    for (int k = 0; k < NUM_VECINOS; k++)
        if (fuentes[k] != destinos[k]) abortar("grafo no simetrico");

    /* --- Memoria y reparto inicial ------------------------------------- */
    Vehiculo *local        = malloc((size_t)n * sizeof(Vehiculo));
    Vehiculo *siguiente    = malloc((size_t)n * sizeof(Vehiculo));
    Vehiculo *salientes    = malloc((size_t)n * sizeof(Vehiculo));
    Vehiculo *envio        = malloc((size_t)n * sizeof(Vehiculo));
    Vehiculo *recepcion    = malloc((size_t)n * sizeof(Vehiculo));
    int      *vecino_dest  = malloc((size_t)n * sizeof(int));
    Vehiculo *todos        = (rango == 0) ? malloc((size_t)n * sizeof(Vehiculo)) : NULL;
    if (!local || !siguiente || !salientes || !envio || !recepcion ||
        !vecino_dest || (rango == 0 && !todos))
        abortar("memoria insuficiente");

    int cantidad = distribuir_vehiculos(rango, semilla, n, local);

    /* --- Archivos de trazas (solo rango 0 y solo si io = 1) ------------ */
    FILE *fv = NULL, *fs = NULL, *fm = NULL;
    if (io) {
        if (rango == 0) {
            fv = fopen("resultados_mpi.csv", "w");
            fs = fopen("semaforos_mpi.csv", "w");
            fm = fopen("metricas_mpi.csv", "w");
            if (!fv || !fs || !fm) abortar("no se pudieron crear los CSV");
            fprintf(fv, "paso,vehiculo,arista,origen,destino,posicion,velocidad,perfil\n");
            fprintf(fs, "paso,nodo,horizontal,vertical\n");
            fprintf(fm, "paso,velocidad_media,vehiculos_detenidos,vehiculos_en_cola\n");
        }
        int total = reunir_estado(rango, local, cantidad, todos);
        if (rango == 0) escribir_paso(fv, fs, fm, 0, todos, total);
    }

    /* Intercambio de calentamiento (no medido) para que la biblioteca
       establezca las conexiones antes de iniciar el cronómetro. */
    int ceros[NUM_VECINOS] = {0, 0};
    (void)intercambiar_ocupacion(modo, grafo, destinos, 0u);
    (void)intercambiar_vehiculos(modo, grafo, procesos, destinos, envio,
                                 ceros, recepcion, n);

    Metricas met = {0, 0, 0, 0};
    uint64_t suma_verificacion = 0;
    double t_comp = 0.0, t_comm = 0.0, t_io = 0.0, t;

    MPI_Barrier(MPI_COMM_WORLD);
    double inicio = MPI_Wtime();

    for (int paso = 1; paso <= pasos; paso++) {
        /* Fase 1: ocupación de entradas (comunicación). */
        t = MPI_Wtime();
        unsigned propia = mascara_entradas(local, cantidad);
        t_comp += MPI_Wtime() - t;

        t = MPI_Wtime();
        unsigned ocupacion = intercambiar_ocupacion(modo, grafo, destinos, propia);
        t_comm += MPI_Wtime() - t;

        /* Fase 2: cómputo local con el estado al inicio del paso. */
        t = MPI_Wtime();
        int n_sig = 0, n_sal = 0;
        for (int i = 0; i < cantidad; i++) {
            Vehiculo veh = local[i];
            int v = nasch_velocidad(&veh, distancia_adelante(local, cantidad, i),
                                    semilla, paso);
            int nodo_destino = aristas[veh.arista].destino;
            if (mover(&veh, v, paso, ocupacion)) {
                int k = (destinos[0] == nodo_destino) ? 0 :
                        (destinos[1] == nodo_destino) ? 1 : -1;
                if (k < 0) abortar("el destino no es vecino en el grafo");
                vecino_dest[n_sal] = k;
                salientes[n_sal++] = veh;
            } else {
                siguiente[n_sig++] = veh;
            }
        }
        /* Empaquetado ordenado por vecino destino (orden del grafo). */
        int conteos_envio[NUM_VECINOS] = {0, 0}, m = 0;
        for (int k = 0; k < NUM_VECINOS; k++)
            for (int j = 0; j < n_sal; j++)
                if (vecino_dest[j] == k) { envio[m++] = salientes[j]; conteos_envio[k]++; }
        t_comp += MPI_Wtime() - t;

        /* Fase 3: transferencia de vehículos (comunicación). */
        t = MPI_Wtime();
        int n_rec = intercambiar_vehiculos(modo, grafo, procesos, destinos,
                                           envio, conteos_envio,
                                           recepcion, n - n_sig);
        t_comm += MPI_Wtime() - t;

        /* Fase 4: consolidación, verificación local y métricas. */
        t = MPI_Wtime();
        memcpy(siguiente + n_sig, recepcion, (size_t)n_rec * sizeof(Vehiculo));
        n_sig += n_rec;
        Vehiculo *tmp = local; local = siguiente; siguiente = tmp;
        cantidad = n_sig;
        if (verificar_exclusion(local, cantidad) != 0)
            abortar("dos vehiculos ocupan la misma celda");
        for (int i = 0; i < cantidad; i++)
            suma_verificacion += huella(&local[i], paso);
        met.cruces += n_sal;
        if (paso > CALENTAMIENTO) acumular_metricas(&met, local, cantidad);
        t_comp += MPI_Wtime() - t;

        /* Fase 5 (opcional): reunión y escritura de trazas. */
        if (io) {
            t = MPI_Wtime();
            int total = reunir_estado(rango, local, cantidad, todos);
            if (rango == 0) {
                if (total != n) abortar("no se conserva el numero de vehiculos");
                escribir_paso(fv, fs, fm, paso, todos, total);
            }
            t_io += MPI_Wtime() - t;
        }
    }

    MPI_Barrier(MPI_COMM_WORLD);
    double t_sim = MPI_Wtime() - inicio;

    /* --- Reducciones finales ------------------------------------------- */
    double loc[4] = {t_sim, t_comp, t_comm, t_io}, maxt[4];
    MPI_Reduce(loc, maxt, 4, MPI_DOUBLE, MPI_MAX, 0, MPI_COMM_WORLD);

    long long locm[5] = {met.suma_velocidad, met.detenidos, met.en_cola,
                         met.cruces, cantidad}, glob[5];
    MPI_Reduce(locm, glob, 5, MPI_LONG_LONG, MPI_SUM, 0, MPI_COMM_WORLD);

    unsigned long long cs_local = suma_verificacion, cs = 0;
    MPI_Reduce(&cs_local, &cs, 1, MPI_UNSIGNED_LONG_LONG, MPI_SUM, 0,
               MPI_COMM_WORLD);

    if (rango == 0) {
        if (glob[4] != n) abortar("no se conserva el numero de vehiculos");
        double medidos = (double)(pasos - CALENTAMIENTO);
        double vel = glob[0] / (medidos * n);
        double det = glob[1] / medidos, col = glob[2] / medidos;
        double flujo = (double)glob[3] / pasos;

        FILE *ft = fopen("tiempos_mpi.csv", "a");
        if (!ft) abortar("no se pudo abrir tiempos_mpi.csv");
        fseek(ft, 0, SEEK_END);
        if (ftell(ft) == 0)
            fprintf(ft, "version,modo,procesos,semilla,vehiculos,pasos,io,"
                        "t_sim,t_comp,t_comm,t_io,vel_media,detenidos,"
                        "en_cola,flujo,checksum\n");
        fprintf(ft, "mpi,%d,%d,%llu,%d,%d,%d,%.6e,%.6e,%.6e,%.6e,"
                    "%.6f,%.4f,%.4f,%.6f,%016llx\n",
                modo, procesos, (unsigned long long)semilla, n, pasos, io,
                maxt[0], maxt[1], maxt[2], maxt[3], vel, det, col, flujo, cs);
        fclose(ft);

        printf("MPI modo=%d P=%d semilla=%llu N=%d pasos=%d io=%d | "
               "vel=%.4f det=%.2f cola=%.2f flujo=%.4f | t_sim=%.6f "
               "t_comp=%.6f t_comm=%.6f t_io=%.6f | checksum=%016llx\n",
               modo, procesos, (unsigned long long)semilla, n, pasos, io,
               vel, det, col, flujo, maxt[0], maxt[1], maxt[2], maxt[3], cs);
        if (io) { fclose(fv); fclose(fs); fclose(fm); }
    }

    free(local); free(siguiente); free(salientes); free(envio);
    free(recepcion); free(vecino_dest); free(todos);
    MPI_Type_free(&tipo_vehiculo);
    MPI_Comm_free(&grafo);
    MPI_Finalize();
    return EXIT_SUCCESS;
}
