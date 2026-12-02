#!/usr/bin/env python3
"""Visualización animada de la red urbana 2x2 y gráfica de métricas.

Ejemplos:
  python3 visualizar_red.py --csv resultados_mpi.csv --semaforos semaforos_mpi.csv \
          --metricas metricas_mpi.csv --guardar paralelo_mpi.gif
  python3 visualizar_red.py --csv resultados_mpi.csv --semaforos semaforos_mpi.csv \
          --metricas metricas_mpi.csv --png metricas_mpi.png
"""
import argparse
import pandas as pd
import matplotlib
import matplotlib.pyplot as plt
from matplotlib.animation import FuncAnimation
from matplotlib.lines import Line2D

LONGITUD_TRAMO = 30
VMAX_GLOBAL = 6          # mayor velocidad máxima entre los perfiles
SEPARACION_CARRIL = 0.03  # desplazamiento lateral para separar sentidos

NODOS = {
    0: ("A", 0.0, 1.0),
    1: ("B", 1.0, 1.0),
    2: ("C", 0.0, 0.0),
    3: ("D", 1.0, 0.0),
}


def coordenada_vehiculo(fila):
    """Interpola la posición del vehículo sobre su tramo y la desplaza a la
    derecha del sentido de circulación para separar los dos carriles."""
    _, x1, y1 = NODOS[int(fila["origen"])]
    _, x2, y2 = NODOS[int(fila["destino"])]
    t = float(fila["posicion"]) / LONGITUD_TRAMO
    dx, dy = x2 - x1, y2 - y1
    nx, ny = dy, -dx                      # normal a la derecha del sentido
    return (x1 + dx * t + SEPARACION_CARRIL * nx,
            y1 + dy * t + SEPARACION_CARRIL * ny)


def graficar_metricas(metricas, ruta_png):
    """Serie temporal: velocidad en el eje izquierdo y conteos en el derecho."""
    plt.rcParams.update({"font.size": 7.5, "lines.linewidth": 0.7})
    fig, ax = plt.subplots(figsize=(3.5, 2.5))
    ax.plot(metricas["paso"], metricas["velocidad_media"], color="tab:blue",
            label="Velocidad media")
    ax.set_xlabel("Paso de simulación")
    ax.set_ylabel("Velocidad media (celdas/paso)", color="tab:blue")
    ax2 = ax.twinx()
    ax2.plot(metricas["paso"], metricas["vehiculos_detenidos"],
             color="tab:orange", label="Vehículos detenidos")
    ax2.plot(metricas["paso"], metricas["vehiculos_en_cola"],
             color="tab:green", label="Vehículos en cola")
    ax2.set_ylabel("Número de vehículos")
    ax.axvline(50, color="gray", linestyle=":", linewidth=1)
    ax.text(53, ax.get_ylim()[1], "fin del calentamiento", fontsize=6,
            color="gray", va="top")
    ax.grid(alpha=0.3)
    lineas = ax.get_lines()[:1] + ax2.get_lines()
    fig.legend(lineas, ["Velocidad media", "Detenidos", "En cola"],
               loc="lower center", ncol=3, fontsize=6.5, frameon=False)
    fig.tight_layout(rect=(0, 0.07, 1, 1), pad=0.3)
    if ruta_png:
        fig.savefig(ruta_png, dpi=300)
        print(f"Grafica guardada en {ruta_png}")
    else:
        plt.show()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--csv", default="resultados.csv")
    parser.add_argument("--semaforos", default="semaforos.csv")
    parser.add_argument("--metricas", default="metricas.csv")
    parser.add_argument("--intervalo", type=int, default=100)
    parser.add_argument("--guardar", default=None,
                        help="Guardar animación GIF (requiere pillow)")
    parser.add_argument("--grafica", action="store_true",
                        help="Mostrar la gráfica de métricas en pantalla")
    parser.add_argument("--png", default=None,
                        help="Guardar la gráfica de métricas en un PNG")
    args = parser.parse_args()

    datos = pd.read_csv(args.csv)
    semaforos = pd.read_csv(args.semaforos)
    metricas = pd.read_csv(args.metricas)

    if args.grafica or args.png:
        if args.png:
            matplotlib.use("Agg")
        graficar_metricas(metricas, args.png)
        return

    pasos = sorted(datos["paso"].unique())
    fig, ax = plt.subplots(figsize=(9, 7))
    ax.set_xlim(-0.25, 1.25)
    ax.set_ylim(-0.25, 1.25)
    ax.set_aspect("equal")
    ax.set_xticks([])
    ax.set_yticks([])
    ax.set_title("Simulación de tráfico urbano - Red 2x2 (bidireccional)")

    for (x1, y1, x2, y2) in [(0, 1, 1, 1), (0, 0, 1, 0),
                             (0, 0, 0, 1), (1, 0, 1, 1)]:
        ax.plot([x1, x2], [y1, y2], color="dimgray", linewidth=22, zorder=1)
        ax.plot([x1, x2], [y1, y2], color="white", linewidth=1.2,
                linestyle="--", zorder=2)

    for _, (nombre, x, y) in NODOS.items():
        ax.scatter([x], [y], s=850, color="#2563eb", edgecolors="white",
                   linewidths=2, zorder=4)
        ax.text(x, y, nombre, color="white", weight="bold",
                ha="center", va="center", zorder=5)

    semaforo_artistas = {}
    for nodo, (_, x, y) in NODOS.items():
        h = ax.scatter([x + 0.075], [y + 0.075], s=95, color="red",
                       edgecolors="black", zorder=6)
        v = ax.scatter([x - 0.075], [y - 0.075], s=95, color="red",
                       edgecolors="black", zorder=6)
        semaforo_artistas[nodo] = (h, v)

    vehiculos_plot = ax.scatter([], [], s=55, c=[], cmap="viridis", vmin=0,
                                vmax=VMAX_GLOBAL, edgecolors="black",
                                linewidths=0.5, zorder=7)
    fig.colorbar(vehiculos_plot, ax=ax, label="Velocidad (celdas/paso)")
    info = ax.text(0.02, 0.02, "", transform=ax.transAxes,
                   bbox={"facecolor": "white", "alpha": 0.85,
                         "edgecolor": "none"}, zorder=8)
    leyenda = [
        Line2D([0], [0], marker="o", color="w", label="Semáforo verde",
               markerfacecolor="green", markersize=8),
        Line2D([0], [0], marker="o", color="w", label="Semáforo rojo",
               markerfacecolor="red", markersize=8),
    ]
    ax.legend(handles=leyenda, loc="upper center", ncol=2,
              bbox_to_anchor=(0.5, -0.03), frameon=False)

    def actualizar(indice):
        paso = int(pasos[indice])
        estado = datos[datos["paso"] == paso]
        coords = [coordenada_vehiculo(fila) for _, fila in estado.iterrows()]
        vehiculos_plot.set_offsets(coords if coords else [])
        vehiculos_plot.set_array(estado["velocidad"].to_numpy())

        for _, fila in semaforos[semaforos["paso"] == paso].iterrows():
            nodo = next(k for k, v in NODOS.items() if v[0] == fila["nodo"])
            h, v = semaforo_artistas[nodo]
            h.set_color("green" if fila["horizontal"] == "VERDE" else "red")
            v.set_color("green" if fila["vertical"] == "VERDE" else "red")

        met = metricas[metricas["paso"] == paso].iloc[0]
        info.set_text(
            f"Paso: {paso} | Vehículos: {len(estado)}\n"
            f"Velocidad media: {met['velocidad_media']:.2f}\n"
            f"Detenidos: {int(met['vehiculos_detenidos'])} | "
            f"En cola: {int(met['vehiculos_en_cola'])}"
        )
        return [vehiculos_plot, info]

    animacion = FuncAnimation(fig, actualizar, frames=len(pasos),
                              interval=args.intervalo, blit=False, repeat=True)
    if args.guardar:
        animacion.save(args.guardar, writer="pillow", fps=10, dpi=60)
        print(f"Animación guardada en {args.guardar}")
        plt.close(fig)
    else:
        plt.show()


if __name__ == "__main__":
    main()
