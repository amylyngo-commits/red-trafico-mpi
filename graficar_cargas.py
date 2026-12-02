#!/usr/bin/env python3
"""Agrega los resultados de correr_comparacion_cargas.sh.

Para cada combinación (versión, esquema, io, carga, semilla) toma la mediana
de las repeticiones de medición; después calcula media y desviación estándar
sobre las 5 semillas. Comprueba además que todas las variantes producen la
misma suma de verificación que la versión secuencial.
Salidas: resumen_cargas.csv, comparacion_cargas.png, tiempos_por_esquema.png
"""
import pandas as pd
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

# Figuras al ancho de una columna IEEE (3,5 in) con texto de 7-8 pt.
plt.rcParams.update({"font.size": 7.5, "legend.fontsize": 6.5,
                     "lines.markersize": 4})

NOMBRES = {(-1, 0): "Secuencial", (0, 0): "MPI vecindad",
           (1, 0): "MPI Sendrecv", (2, 0): "MPI global",
           (0, 1): "MPI vecindad + E/S"}

mpi = pd.read_csv("tiempos_mpi.csv")
seq = pd.read_csv("tiempos_seq.csv")
datos = pd.concat([mpi, seq], ignore_index=True)
datos["esquema"] = [NOMBRES[(m, i)] for m, i in zip(datos["modo"], datos["io"])]

# 1) Verificación de equivalencia secuencial / paralelo.
ref = seq.groupby(["semilla", "vehiculos"])["checksum"].first()
coinciden = sum(ref[(r.semilla, r.vehiculos)] == r.checksum
                for r in mpi.itertuples())
print(f"Sumas de verificacion iguales a la secuencial: {coinciden}/{len(mpi)}")

# 2) Mediana de repeticiones por semilla; luego media y desviación.
claves = ["esquema", "vehiculos", "semilla"]
columnas = ["t_sim", "t_comp", "t_comm", "t_io", "vel_media",
            "detenidos", "en_cola", "flujo"]
por_semilla = datos.groupby(claves)[columnas].median().reset_index()
pasos = int(datos["pasos"].iloc[0])
for c in ["t_sim", "t_comp", "t_comm", "t_io"]:
    por_semilla[c + "_us_paso"] = por_semilla[c] / pasos * 1e6
por_semilla["comm_pct"] = 100 * por_semilla["t_comm"] / por_semilla["t_sim"]
por_semilla["io_pct"] = 100 * por_semilla["t_io"] / por_semilla["t_sim"]

resumen = (por_semilla.groupby(["esquema", "vehiculos"])
           .agg(["mean", "std"]).drop(columns="semilla", level=0))
resumen.columns = [f"{a}_{b}" for a, b in resumen.columns]
resumen = resumen.reset_index()
resumen.to_csv("resumen_cargas.csv", index=False, float_format="%.6g")

pd.set_option("display.width", 250)
pd.set_option("display.max_columns", 50)
vista = ["esquema", "vehiculos", "t_sim_us_paso_mean", "t_sim_us_paso_std",
         "t_comp_us_paso_mean", "t_comm_us_paso_mean", "t_comm_us_paso_std",
         "t_io_us_paso_mean", "comm_pct_mean", "comm_pct_std",
         "io_pct_mean"]
print(resumen[vista].round(3).to_string(index=False))
trafico = resumen[resumen["esquema"] == "Secuencial"]
print(trafico[["vehiculos", "vel_media_mean", "vel_media_std",
               "detenidos_mean", "detenidos_std", "en_cola_mean",
               "en_cola_std", "flujo_mean", "flujo_std"]].round(4)
      .to_string(index=False))

# 3) Figura: dinámica del tráfico frente a la carga.
cargas = sorted(trafico["vehiculos"])
fig, (a1, a2) = plt.subplots(2, 1, figsize=(3.5, 5.6))
a1.errorbar(trafico["vehiculos"], trafico["vel_media_mean"],
            yerr=trafico["vel_media_std"], marker="o", capsize=4,
            label="Velocidad media (celdas/paso)")
a1.errorbar(trafico["vehiculos"], trafico["flujo_mean"],
            yerr=trafico["flujo_std"], marker="s", capsize=4,
            label="Flujo (cruces/paso)")
a1.set_xlabel("Número de vehículos N")
a1.set_ylabel("Valor medio")
a1.set_title("(a) Velocidad y flujo")
a1.set_xticks(cargas)
a1.grid(alpha=0.3)
a1.legend()
for col, et, mk in [("detenidos", "Detenidos (v = 0)", "o"),
                    ("en_cola", "En cola (d ≤ 2)", "^")]:
    a2.errorbar(trafico["vehiculos"], 100 * trafico[col + "_mean"] / trafico["vehiculos"],
                yerr=100 * trafico[col + "_std"] / trafico["vehiculos"],
                marker=mk, capsize=4, label=et)
a2.set_xlabel("Número de vehículos N")
a2.set_ylabel("Porcentaje de la flota (%)")
a2.set_title("(b) Vehículos detenidos y en cola")
a2.set_xticks(cargas)
a2.grid(alpha=0.3)
a2.legend()
fig.tight_layout()
fig.savefig("comparacion_cargas.png", dpi=300)

# 4) Figura: tiempo por paso de cada esquema y desglose.
fig, (b1, b2) = plt.subplots(2, 1, figsize=(3.5, 5.6))
for esquema, mk in [("Secuencial", "o"), ("MPI vecindad", "s"),
                    ("MPI Sendrecv", "^"), ("MPI global", "D"),
                    ("MPI vecindad + E/S", "x")]:
    d = resumen[resumen["esquema"] == esquema]
    b1.errorbar(d["vehiculos"], d["t_sim_us_paso_mean"],
                yerr=d["t_sim_us_paso_std"], marker=mk, capsize=3,
                label=esquema)
b1.set_yscale("log")
b1.set_xlabel("Número de vehículos N")
b1.set_ylabel("Tiempo por paso (µs, escala log)")
b1.set_title("(a) Tiempo total por paso")
b1.set_xticks(cargas)
b1.grid(alpha=0.3, which="both")
b1.legend(ncol=2)
d = resumen[resumen["esquema"] == "MPI vecindad"]
x = list(range(len(d)))
ancho = 0.27
for desp, col, et in [(-ancho, "t_comp", "t_comp"),
                      (0.0, "t_comm", "t_comm"),
                      (ancho, "t_sim", "t_sim")]:
    b2.bar([xi + desp for xi in x], d[col + "_us_paso_mean"], ancho,
           yerr=d[col + "_us_paso_std"], capsize=3, label=et)
for xi, pct, alto, de in zip(x, d["comm_pct_mean"], d["t_sim_us_paso_mean"],
                             d["t_sim_us_paso_std"]):
    b2.text(xi + ancho, alto + de + 0.25, f"{pct:.0f} %", ha="center",
            fontsize=6.5)
b2.set_ylim(0, 1.3 * (d["t_sim_us_paso_mean"] + d["t_sim_us_paso_std"]).max())
b2.text(0.02, 0.62, "% = t_comm / t_sim", transform=b2.transAxes,
        ha="left", fontsize=6.5)
b2.set_xticks(x)
b2.set_xticklabels([str(v) for v in d["vehiculos"]])
b2.set_xlabel("Número de vehículos N")
b2.set_ylabel("Tiempo por paso (µs)")
b2.set_title("(b) Desglose, MPI vecindad sin E/S")
b2.grid(alpha=0.3, axis="y")
b2.legend(loc="upper left")
fig.tight_layout()
fig.savefig("tiempos_por_esquema.png", dpi=300)
print("Figuras guardadas: comparacion_cargas.png, tiempos_por_esquema.png")
