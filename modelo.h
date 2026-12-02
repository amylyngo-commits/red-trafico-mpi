/*
 * modelo.h
 * Modelo de tráfico compartido por la versión secuencial (red_trafico.c)
 * y la versión paralela (red_trafico_mpi.c). Ambas incluyen este archivo,
 * de modo que aplican exactamente las mismas reglas, constantes y
 * generador pseudoaleatorio. Esto permite verificar que la versión MPI
 * reproduce bit a bit la trayectoria de la versión secuencial.
 */
#ifndef MODELO_H
#define MODELO_H

#include <stdint.h>

/* ---------------- Parámetros de la red y del control semafórico -------- */
#define NUM_NODOS        4    /* intersecciones A, B, C, D                */
#define NUM_ARISTAS      8    /* tramos dirigidos                          */
#define LONGITUD_TRAMO   30   /* celdas por tramo (posiciones 0..29)       */
#define CICLO_SEMAFORO   40   /* pasos por ciclo semafórico                */
#define DURACION_VERDE   20   /* pasos de verde por eje                    */
#define DESFASE_NODO     7    /* desfase (pasos) por índice de nodo        */
#define NUM_PERFILES     3    /* perfiles de conductor                     */
#define UMBRAL_COLA      2    /* distancia <= 2 celdas => vehículo en cola */
#define PASOS_DEFECTO    300  /* pasos de simulación                       */
#define CALENTAMIENTO    50   /* pasos iniciales excluidos de las medias   */

typedef struct {
    int origen, destino;  /* nodos extremos del tramo                     */
    int eje;              /* 0 = horizontal, 1 = vertical                 */
    int inversa;          /* tramo en sentido contrario                   */
    int siguiente;        /* tramo de continuación (sin giro en U)        */
} Arista;

typedef struct {
    int id;               /* identificador global único                   */
    int arista;           /* tramo actual                                 */
    int posicion;         /* celda dentro del tramo, 0..LONGITUD_TRAMO-1  */
    int velocidad;        /* celdas/paso                                  */
    int perfil;           /* 0 rápido, 1 estándar, 2 lento (= id mod 3)   */
} Vehiculo;

static const char *const NOMBRES_NODOS[NUM_NODOS] = {"A", "B", "C", "D"};

/* Perfiles heterogéneos: velocidad máxima y probabilidad de frenado. */
static const int    VMAX_PERFIL[NUM_PERFILES]   = {6, 5, 3};
static const double PFRENO_PERFIL[NUM_PERFILES] = {0.12, 0.20, 0.30};

/*  A(0) ----- B(1)        Índices de tramo:
 *   |          |            0: A->B  1: B->A  2: A->C  3: C->A
 *   |          |            4: B->D  5: D->B  6: C->D  7: D->C
 *  C(2) ----- D(3)
 */
static Arista aristas[NUM_ARISTAS] = {
    {0, 1, 0, 1, -1}, {1, 0, 0, 0, -1},
    {0, 2, 1, 3, -1}, {2, 0, 1, 2, -1},
    {1, 3, 1, 5, -1}, {3, 1, 1, 4, -1},
    {2, 3, 0, 7, -1}, {3, 2, 0, 6, -1}
};

/* Asigna a cada tramo su continuación: el primer tramo que sale del nodo
   destino y que no es el tramo inverso (se prohíbe el giro en U).
   Devuelve 0 si todo es correcto y -1 si algún nodo no tiene salida. */
static int inicializar_rutas(void) {
    for (int e = 0; e < NUM_ARISTAS; e++) {
        int nodo = aristas[e].destino;
        aristas[e].siguiente = -1;
        for (int j = 0; j < NUM_ARISTAS; j++) {
            if (aristas[j].origen == nodo && j != aristas[e].inversa) {
                aristas[e].siguiente = j;
                break;
            }
        }
        if (aristas[e].siguiente < 0) return -1;
    }
    return 0;
}

/* Semáforo de tiempo fijo con desfase por nodo: fase = (t + 7n) mod 40. */
static inline int semaforo_verde(int nodo, int paso, int eje) {
    int fase = (paso + DESFASE_NODO * nodo) % CICLO_SEMAFORO;
    int verde_horizontal = (fase < DURACION_VERDE);
    return (eje == 0) ? verde_horizontal : !verde_horizontal;
}

/* ---------------- Generador pseudoaleatorio basado en contador --------- */
/* Función de mezcla SplitMix64: biyección de 64 bits con buena difusión. */
static inline uint64_t mezclar64(uint64_t x) {
    x += 0x9E3779B97F4A7C15ULL;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
    return x ^ (x >> 31);
}

/* Flujo secuencial usado solo para la condición inicial. */
static inline uint64_t siguiente_aleatorio(uint64_t *estado) {
    *estado += 1;
    return mezclar64(*estado);
}

/* Uniforme en [0,1) que depende solo de (semilla, vehículo, paso).
   No depende del proceso que evalúa al vehículo ni del orden de cálculo,
   por lo que el resultado es independiente del número de procesos. */
static inline double uniforme(uint64_t semilla, int id, int paso) {
    uint64_t clave = ((uint64_t)(uint32_t)id << 32) | (uint32_t)paso;
    uint64_t h = mezclar64(semilla ^ mezclar64(clave));
    return (double)(h >> 11) * (1.0 / 9007199254740992.0); /* 53 bits */
}

/* Coloca n vehículos en celdas distintas de las posiciones 0..27 de cada
   tramo (las dos últimas celdas se dejan libres para que ningún vehículo
   empiece ya en la línea de detención). Devuelve -1 si n no cabe. */
static int generar_vehiculos(uint64_t semilla, int n, Vehiculo v[]) {
    const int celdas_validas = LONGITUD_TRAMO - 2;
    if (n < 1 || n > NUM_ARISTAS * celdas_validas) return -1;

    unsigned char ocupada[NUM_ARISTAS][LONGITUD_TRAMO] = {{0}};
    uint64_t estado = semilla;

    for (int i = 0; i < n; i++) {
        int e, p;
        do {
            e = (int)(siguiente_aleatorio(&estado) % NUM_ARISTAS);
            p = (int)(siguiente_aleatorio(&estado) % (uint64_t)celdas_validas);
        } while (ocupada[e][p]);
        ocupada[e][p] = 1;

        v[i].id = i;
        v[i].arista = e;
        v[i].posicion = p;
        v[i].perfil = i % NUM_PERFILES;
        v[i].velocidad = (int)(siguiente_aleatorio(&estado)
                               % (uint64_t)(VMAX_PERFIL[v[i].perfil] + 1));
    }
    return 0;
}

/* ---------------- Reglas de Nagel-Schreckenberg ------------------------ */
/* Distancia (en celdas) al vehículo más cercano por delante en el mismo
   tramo; LONGITUD_TRAMO si no hay ninguno. Como todos los vehículos de un
   tramo pertenecen al mismo proceso, el cálculo es siempre local. */
static int distancia_adelante(const Vehiculo v[], int n, int i) {
    int distancia = LONGITUD_TRAMO;
    for (int j = 0; j < n; j++) {
        if (j == i || v[j].arista != v[i].arista) continue;
        int delta = v[j].posicion - v[i].posicion;
        if (delta > 0 && delta < distancia) distancia = delta;
    }
    return distancia;
}

/* Reglas 1 a 3: aceleración, seguridad y frenado estocástico. */
static inline int nasch_velocidad(const Vehiculo *veh, int distancia,
                                  uint64_t semilla, int paso) {
    int v = veh->velocidad;
    if (v < VMAX_PERFIL[veh->perfil]) v++;              /* R1 */
    if (v >= distancia) v = distancia - 1;              /* R2 (d >= 1) */
    if (v > 0 && uniforme(semilla, veh->id, paso)
                     < PFRENO_PERFIL[veh->perfil]) v--; /* R3 */
    return v;
}

/* Regla 4: avance y cruce. 'ocupacion' tiene el bit e encendido si la
   celda 0 del tramo e estaba ocupada al inicio del paso.
   Devuelve 1 si el vehículo cruzó la intersección, 0 en otro caso. */
static inline int mover(Vehiculo *veh, int v, int paso, unsigned ocupacion) {
    const Arista *a = &aristas[veh->arista];
    int nueva = veh->posicion + v;

    if (nueva < LONGITUD_TRAMO) {                 /* avanza en su tramo */
        veh->posicion = nueva;
        veh->velocidad = v;
        return 0;
    }
    if (semaforo_verde(a->destino, paso, a->eje) &&
        !(ocupacion & (1u << a->siguiente))) {    /* cruza */
        veh->arista = a->siguiente;
        veh->posicion = 0;
        veh->velocidad = 0;
        return 1;
    }
    veh->posicion = LONGITUD_TRAMO - 1;           /* espera en la línea */
    veh->velocidad = 0;
    return 0;
}

/* Máscara de bits con las celdas 0 ocupadas en el conjunto v[0..n-1]. */
static inline unsigned mascara_entradas(const Vehiculo v[], int n) {
    unsigned m = 0;
    for (int i = 0; i < n; i++)
        if (v[i].posicion == 0) m |= 1u << v[i].arista;
    return m;
}

/* Comprueba la exclusión: ninguna celda con dos vehículos. 0 = correcto. */
static int verificar_exclusion(const Vehiculo v[], int n) {
    unsigned char celda[NUM_ARISTAS][LONGITUD_TRAMO] = {{0}};
    for (int i = 0; i < n; i++) {
        if (v[i].posicion < 0 || v[i].posicion >= LONGITUD_TRAMO) return -1;
        if (celda[v[i].arista][v[i].posicion]++) return -1;
    }
    return 0;
}

/* Huella de un vehículo en un paso; su suma módulo 2^64 sobre todos los
   vehículos y pasos es una suma de verificación independiente del orden
   y de la partición entre procesos. */
static inline uint64_t huella(const Vehiculo *v, int paso) {
    uint64_t x = ((uint64_t)(uint32_t)paso << 32) | (uint32_t)v->id;
    uint64_t y = ((uint64_t)(uint32_t)v->arista << 40)
               | ((uint64_t)(uint32_t)v->posicion << 20)
               | (uint32_t)v->velocidad;
    return mezclar64(mezclar64(x) ^ y);
}

/* Acumuladores de métricas de tráfico. */
typedef struct {
    long long suma_velocidad;   /* suma de v sobre vehículos y pasos      */
    long long detenidos;        /* suma de vehículos con v = 0            */
    long long en_cola;          /* suma de vehículos con distancia <= 2   */
    long long cruces;           /* vehículos que cruzaron intersecciones  */
} Metricas;

static inline void acumular_metricas(Metricas *m, const Vehiculo v[], int n) {
    for (int i = 0; i < n; i++) {
        m->suma_velocidad += v[i].velocidad;
        if (v[i].velocidad == 0) m->detenidos++;
        if (distancia_adelante(v, n, i) <= UMBRAL_COLA) m->en_cola++;
    }
}

#endif /* MODELO_H */
