#!/usr/bin/env python3
"""Genera los diagramas del artículo (Fig. 1 a Fig. 3) al ancho de una
columna IEEE (3,5 in) y a 300 ppp, con texto de 7-9 pt a tamaño impreso."""
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import FancyBboxPatch, FancyArrowPatch

plt.rcParams.update({"font.size": 8, "font.family": "DejaVu Sans"})

POS = {0: (0.0, 1.0), 1: (1.0, 1.0), 2: (0.0, 0.0), 3: (1.0, 0.0)}
NOMBRE = {0: "A", 1: "B", 2: "C", 3: "D"}
# (origen, destino, índice de tramo); anillo 1: e0->e4->e7->e3; anillo 2: e2->e6->e5->e1
ANILLO1 = [(0, 1, 0), (1, 3, 4), (3, 2, 7), (2, 0, 3)]
ANILLO2 = [(0, 2, 2), (2, 3, 6), (3, 1, 5), (1, 0, 1)]


def flecha(ax, a, b, desplaz, color, estilo, etiqueta):
    (x1, y1), (x2, y2) = POS[a], POS[b]
    dx, dy = x2 - x1, y2 - y1
    nx, ny = dy * desplaz, -dx * desplaz
    m = 0.13
    p1 = (x1 + dx * m + nx, y1 + dy * m + ny)
    p2 = (x2 - dx * m + nx, y2 - dy * m + ny)
    ax.add_patch(FancyArrowPatch(p1, p2, arrowstyle="-|>", mutation_scale=10,
                                 color=color, linestyle=estilo, linewidth=1.4))
    cx, cy = (p1[0] + p2[0]) / 2 + nx * 2.6, (p1[1] + p2[1]) / 2 + ny * 2.6
    ax.text(cx, cy, etiqueta, fontsize=7, ha="center", va="center",
            color=color)


def figura_red():
    fig, ax = plt.subplots(figsize=(3.5, 3.3))
    for a, b, e in ANILLO1:
        flecha(ax, a, b, 0.05, "#1f4e9c", "-", f"e{e}")
    for a, b, e in ANILLO2:
        flecha(ax, a, b, 0.05, "#c0392b", "--", f"e{e}")
    for n, (x, y) in POS.items():
        ax.add_patch(plt.Circle((x, y), 0.1, color="#e8eef8", ec="black",
                                lw=1.0, zorder=3))
        ax.text(x, y + 0.02, NOMBRE[n], ha="center", va="center",
                weight="bold", fontsize=10, zorder=4)
        ax.text(x, y - 0.05, f"+{7*n}", ha="center", va="center",
                fontsize=6.5, zorder=4)
    ax.text(0.5, 0.5, "Anillo 1 (continuo):\ne0→e4→e7→e3\n\n"
            "Anillo 2 (discontinuo):\ne2→e6→e5→e1",
            ha="center", va="center", fontsize=7,
            bbox=dict(boxstyle="round", fc="white", ec="0.6"))
    ax.text(0.5, -0.29, "Horizontal: eje 0 · Vertical: eje 1 · 30 celdas por "
            "tramo", ha="center", va="center", fontsize=7)
    ax.set_xlim(-0.25, 1.25)
    ax.set_ylim(-0.36, 1.22)
    ax.set_aspect("equal")
    ax.axis("off")
    fig.tight_layout(pad=0.2)
    fig.savefig("fig1_red.png", dpi=300)


def caja(ax, x, y, w, h, titulo, texto, color):
    ax.add_patch(FancyBboxPatch((x, y), w, h, boxstyle="round,pad=0.008",
                                fc=color, ec="black", lw=0.8))
    if texto:
        ax.text(x + w / 2, y + h * 0.68, titulo, ha="center", va="center",
                weight="bold", fontsize=7.5)
        ax.text(x + w / 2, y + h * 0.30, texto, ha="center", va="center",
                fontsize=7)
    else:
        ax.text(x + w / 2, y + h / 2, titulo, ha="center", va="center",
                fontsize=7.5)


def figura_particion():
    fig, ax = plt.subplots(figsize=(3.5, 2.6))
    cajas = {0: (0.0, 0.6), 1: (0.6, 0.6), 2: (0.0, 0.0), 3: (0.6, 0.0)}
    propios = {0: "e0, e2", 1: "e1, e4", 2: "e3, e6", 3: "e5, e7"}
    vec = {0: "{1, 2}", 1: "{0, 3}", 2: "{0, 3}", 3: "{1, 2}"}
    for r, (x, y) in cajas.items():
        caja(ax, x, y, 0.4, 0.32, f"Rango {r} (nodo {NOMBRE[r]})",
             f"tramos: {propios[r]}\nvecinos: {vec[r]}", "#eef6ee")
    for a, b in [(0, 1), (2, 3), (0, 2), (1, 3)]:
        (xa, ya), (xb, yb) = cajas[a], cajas[b]
        if ya == yb:
            p1, p2 = (xa + 0.41, ya + 0.16), (xb - 0.01, yb + 0.16)
        else:
            p1, p2 = (xa + 0.2, ya - 0.01), (xb + 0.2, yb + 0.33)
        ax.add_patch(FancyArrowPatch(p1, p2, arrowstyle="<|-|>",
                                     mutation_scale=9, color="#1f4e9c",
                                     lw=1.3))
    ax.text(0.5, -0.1, "indegree = outdegree = 2, reorder = 0",
            ha="center", fontsize=7, style="italic")
    ax.set_xlim(-0.03, 1.03)
    ax.set_ylim(-0.16, 0.95)
    ax.axis("off")
    fig.tight_layout(pad=0.2)
    fig.savefig("fig2_particion.png", dpi=300)


def figura_paso():
    fig, ax = plt.subplots(figsize=(3.5, 3.0))
    fases = [
        ("1. Ocupación de entradas", "máscara de celdas 0 · Neighbor_allgather", "#e3f0fb", "t_comm"),
        ("2. Cómputo local", "reglas R1–R4 · clasificación de cruces", "#fdf1e0", "t_comp"),
        ("3. Transferencia", "Neighbor_alltoall + Neighbor_alltoallv", "#e6f4e6", "t_comm"),
        ("4. Consolidación", "unión · exclusión · métricas · huella", "#f2e6f6", "t_comp"),
        ("5. Trazas (solo io = 1)", "Gather/Gatherv · CSV en el rango 0", "#eeeeee", "t_io"),
    ]
    h, sep = 0.15, 0.05
    for i, (t, d, c, reloj) in enumerate(fases):
        y = 1 - (i + 1) * h - i * sep
        caja(ax, 0.0, y, 0.8, h, t, d, c)
        ax.text(0.85, y + h / 2, reloj, ha="left", va="center", fontsize=7.5,
                style="italic")
        if i < len(fases) - 1:
            ax.add_patch(FancyArrowPatch((0.4, y - 0.004),
                                         (0.4, y - sep + 0.004),
                                         arrowstyle="-|>", mutation_scale=8))
    ax.set_xlim(-0.02, 1.02)
    ax.set_ylim(1 - 5 * h - 4 * sep - 0.02, 1.01)
    ax.axis("off")
    fig.tight_layout(pad=0.2)
    fig.savefig("fig3_paso.png", dpi=300)


if __name__ == "__main__":
    figura_red()
    figura_particion()
    figura_paso()
    print("Generadas: fig1_red.png, fig2_particion.png, fig3_paso.png")
