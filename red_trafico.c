/*
 * red_trafico.c
 * Versión secuencial de referencia del simulador de tráfico de la red 2x2.
 * Usa el mismo modelo (modelo.h) que la versión MPI; con los mismos
 * parámetros ambas deben producir la misma suma de verificación.
 *
 * Uso: ./red_trafico [semilla] [vehiculos] [pasos] [io]
 *   io = 1 escribe resultados.csv, semaforos.csv y metricas.csv.
 * Al terminar añade una fila a tiempos_seq.csv.
 */
#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "modelo.h"

static double reloj(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + 1e-9 * (double)ts.tv_nsec;
}

static void escribir_paso(FILE *fv, FILE *fs, FILE *fm, int paso,
                          const Vehiculo v[], int n) {
    long long suma = 0;
    int detenidos = 0, cola = 0;
    for (int i = 0; i < n; i++) {
        const Arista *a = &aristas[v[i].arista];
        fprintf(fv, "%d,%d,%d,%d,%d,%d,%d,%d\n", paso, v[i].id, v[i].arista,
                a->origen, a->destino, v[i].posicion, v[i].velocidad,
                v[i].perfil);
        suma += v[i].velocidad;
        if (v[i].velocidad == 0) detenidos++;
        if (distancia_adelante(v, n, i) <= UMBRAL_COLA) cola++;
    }
    for (int nodo = 0; nodo < NUM_NODOS; nodo++) {
        int h = semaforo_verde(nodo, paso, 0);
        fprintf(fs, "%d,%s,%s,%s\n", paso, NOMBRES_NODOS[nodo],
                h ? "VERDE" : "ROJO", h ? "ROJO" : "VERDE");
    }
    fprintf(fm, "%d,%.4f,%d,%d\n", paso, (double)suma / n, detenidos, cola);
}

int main(int argc, char **argv) {
    uint64_t semilla = (argc > 1) ? strtoull(argv[1], NULL, 10) : 12345ULL;
    int n     = (argc > 2) ? atoi(argv[2]) : 24;
    int pasos = (argc > 3) ? atoi(argv[3]) : PASOS_DEFECTO;
    int io    = (argc > 4) ? atoi(argv[4]) : 0;

    if (n < 1 || n > NUM_ARISTAS * (LONGITUD_TRAMO - 2) || pasos <= CALENTAMIENTO) {
        fprintf(stderr, "Parametros invalidos\n");
        return EXIT_FAILURE;
    }
    if (inicializar_rutas() != 0) {
        fprintf(stderr, "Existe un nodo sin salida\n");
        return EXIT_FAILURE;
    }

    Vehiculo *actual = malloc((size_t)n * sizeof(Vehiculo));
    Vehiculo *nuevo  = malloc((size_t)n * sizeof(Vehiculo));
    if (!actual || !nuevo || generar_vehiculos(semilla, n, actual) != 0) {
        fprintf(stderr, "No se pudo inicializar la simulacion\n");
        return EXIT_FAILURE;
    }

    FILE *fv = NULL, *fs = NULL, *fm = NULL;
    if (io) {
        fv = fopen("resultados.csv", "w");
        fs = fopen("semaforos.csv", "w");
        fm = fopen("metricas.csv", "w");
        if (!fv || !fs || !fm) { perror("CSV"); return EXIT_FAILURE; }
        fprintf(fv, "paso,vehiculo,arista,origen,destino,posicion,velocidad,perfil\n");
        fprintf(fs, "paso,nodo,horizontal,vertical\n");
        fprintf(fm, "paso,velocidad_media,vehiculos_detenidos,vehiculos_en_cola\n");
        escribir_paso(fv, fs, fm, 0, actual, n);
    }

    Metricas met = {0, 0, 0, 0};
    uint64_t suma_verificacion = 0;
    double t_io = 0.0, inicio = reloj();

    for (int paso = 1; paso <= pasos; paso++) {
        /* Ocupación de las celdas de entrada al inicio del paso. */
        unsigned ocupacion = mascara_entradas(actual, n);

        /* Actualización síncrona: todo se calcula con el estado 'actual'. */
        for (int i = 0; i < n; i++) {
            nuevo[i] = actual[i];
            int v = nasch_velocidad(&actual[i],
                                    distancia_adelante(actual, n, i),
                                    semilla, paso);
            met.cruces += mover(&nuevo[i], v, paso, ocupacion);
        }
        Vehiculo *tmp = actual; actual = nuevo; nuevo = tmp;

        if (verificar_exclusion(actual, n) != 0) {
            fprintf(stderr, "Paso %d: dos vehiculos en la misma celda\n", paso);
            return EXIT_FAILURE;
        }
        for (int i = 0; i < n; i++) suma_verificacion += huella(&actual[i], paso);
        if (paso > CALENTAMIENTO) acumular_metricas(&met, actual, n);

        if (io) {
            double t = reloj();
            escribir_paso(fv, fs, fm, paso, actual, n);
            t_io += reloj() - t;
        }
    }
    double t_sim = reloj() - inicio;

    double medidos = (double)(pasos - CALENTAMIENTO);
    double vel = met.suma_velocidad / (medidos * n);
    double det = met.detenidos / medidos, col = met.en_cola / medidos;
    double flujo = (double)met.cruces / pasos;

    FILE *ft = fopen("tiempos_seq.csv", "a");
    if (ft) {
        fseek(ft, 0, SEEK_END);
        if (ftell(ft) == 0)
            fprintf(ft, "version,modo,procesos,semilla,vehiculos,pasos,io,"
                        "t_sim,t_comp,t_comm,t_io,vel_media,detenidos,"
                        "en_cola,flujo,checksum\n");
        fprintf(ft, "seq,-1,1,%llu,%d,%d,%d,%.6e,%.6e,%.6e,%.6e,"
                    "%.6f,%.4f,%.4f,%.6f,%016llx\n",
                (unsigned long long)semilla, n, pasos, io, t_sim,
                t_sim - t_io, 0.0, t_io, vel, det, col, flujo,
                (unsigned long long)suma_verificacion);
        fclose(ft);
    }

    printf("SEQ semilla=%llu N=%d pasos=%d io=%d | vel=%.4f det=%.2f "
           "cola=%.2f flujo=%.4f | t_sim=%.6f | checksum=%016llx\n",
           (unsigned long long)semilla, n, pasos, io, vel, det, col, flujo,
           t_sim, (unsigned long long)suma_verificacion);

    if (io) { fclose(fv); fclose(fs); fclose(fm); }
    free(actual); free(nuevo);
    return EXIT_SUCCESS;
}
