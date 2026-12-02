#!/usr/bin/env python3
"""Aceleración frente a la versión secuencial y prueba t de Welch entre
esquemas de comunicación (mediana de repeticiones por semilla, n = 5)."""
import math
import pandas as pd

mpi = pd.read_csv("tiempos_mpi.csv")
seq = pd.read_csv("tiempos_seq.csv")
mpi = mpi[mpi["io"] == 0]
seq_med = seq.groupby(["vehiculos", "semilla"])["t_sim"].median()
mpi_med = mpi.groupby(["modo", "vehiculos", "semilla"])[["t_sim", "t_comm"]].median()


def welch(a, b):
    ma, mb = a.mean(), b.mean()
    va, vb = a.var(ddof=1) / len(a), b.var(ddof=1) / len(b)
    t = (ma - mb) / math.sqrt(va + vb)
    gl = (va + vb) ** 2 / (va ** 2 / (len(a) - 1) + vb ** 2 / (len(b) - 1))
    return t, gl


print("N  esquema  speedup_media  speedup_std  eficiencia(%)")
for n in sorted(mpi["vehiculos"].unique()):
    for modo, nombre in [(0, "vecindad"), (1, "sendrecv"), (2, "global")]:
        s = seq_med.loc[n] / mpi_med.loc[(modo, n)]["t_sim"]
        print(f"{n:3d} {nombre:9s} {s.mean():6.3f} {s.std():6.3f} {100*s.mean()/4:6.1f}")

print("\nWelch t (t_comm vecindad vs otro), gl aproximados")
for n in sorted(mpi["vehiculos"].unique()):
    a = mpi_med.loc[(0, n)]["t_comm"]
    for modo, nombre in [(1, "sendrecv"), (2, "global")]:
        b = mpi_med.loc[(modo, n)]["t_comm"]
        t, gl = welch(a, b)
        print(f"N={n:3d} vecindad vs {nombre:8s}: t={t:6.2f} gl={gl:4.1f} "
              f"reduccion={100*(1-a.mean()/b.mean()):5.1f}%")
