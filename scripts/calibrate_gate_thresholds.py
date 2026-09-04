#!/usr/bin/env python3
"""calibrate_gate_thresholds.py — analiza resultados del pilot batch de shadow gate
y recomienda umbrales Jaccard (A3C-S) y cosine (A3D-S).

Uso:
    python scripts/calibrate_gate_thresholds.py <results_dir>

donde <results_dir> es el directorio de resultados del pilot batch
(e.g. results/20260903-123456_benchmark_pilot_shadow/).
"""

import sys
import os
import re
import numpy as np
import pandas as pd
from pathlib import Path


def parse_n(instance_name: str) -> int:
    m = re.search(r"coord(\d+)-", instance_name)
    return int(m.group(1)) if m else 0


def load_events(results_dir: Path) -> pd.DataFrame:
    events_path = results_dir / "events.csv"
    if not events_path.exists():
        raise FileNotFoundError(f"No se encontró events.csv en {results_dir}")
    df = pd.read_csv(events_path, low_memory=False)
    return df


def filter_gate_rows(df: pd.DataFrame, algoritmo: str) -> pd.DataFrame:
    algorithm_col = "algoritmo" if "algoritmo" in df.columns else "algorithm"
    mask = (
        (df[algorithm_col] == algoritmo)
        & (df["dual_gate_applicable"] == 1)
    )
    return df[mask].copy()


def percentile_report(values: np.ndarray, label: str, percentiles=(5, 10, 25, 50, 75, 90)):
    print(f"\n  {label} (n={len(values)}):")
    for p in percentiles:
        print(f"    P{p:02d} = {np.percentile(values, p):.4f}")
    print(f"    mean = {values.mean():.4f}  std = {values.std():.4f}")
    print(f"    min  = {values.min():.4f}  max = {values.max():.4f}")


def analyze_a3c(df: pd.DataFrame):
    rows = filter_gate_rows(df, "A3C-pilot")
    if rows.empty:
        print("\n[A3C-pilot] No hay filas con dual_gate_applicable=1")
        return

    print(f"\n{'='*60}")
    print(f"A3C-pilot — señales de gate de cliente (n_filas={len(rows)})")
    print(f"{'='*60}")

    density = rows["dual_gate_density"].dropna().values
    jaccard = rows["dual_gate_jaccard"].dropna().values
    jaccard = jaccard[jaccard >= 0]  # -1 indica primera llamada (bypass)

    percentile_report(density, "dual_gate_density")
    percentile_report(jaccard, "dual_gate_jaccard (top-20%)")

    # Por tamaño de instancia
    instance_col = "instancia" if "instancia" in rows.columns else "instance"
    rows["n"] = rows[instance_col].apply(parse_n)
    print("\n  Jaccard por n (mediana | P10):")
    for n_val in sorted(rows["n"].unique()):
        sub = rows[rows["n"] == n_val]["dual_gate_jaccard"].dropna()
        sub = sub[sub >= 0].values
        if len(sub) > 0:
            print(f"    n={n_val:3d}: mediana={np.median(sub):.4f}  P10={np.percentile(sub,10):.4f}  n_obs={len(sub)}")

    p10_density = np.percentile(density, 10) if len(density) > 0 else 0.0
    p10_jaccard = np.percentile(jaccard, 10) if len(jaccard) > 0 else 0.0

    print(f"\n  RECOMENDACION A3C-S:")
    print(f"    stabilized_customer_density_threshold = {p10_density:.4f}  (P10={p10_density:.4f}, diseño=0.17)")
    print(f"    stabilized_customer_jaccard_threshold = {p10_jaccard:.4f}  (P10 del jaccard observado)")

    # Tasa de paso estimada con umbrales P10
    if len(density) > 0 and len(jaccard) > 0:
        pass_density = (density >= p10_density).mean()
        pass_jaccard = (jaccard >= p10_jaccard).mean()
        pass_both = ((density >= p10_density) & (rows["dual_gate_jaccard"].dropna().values >= p10_jaccard)).mean()
        print(f"\n  Tasa de paso estimada (AND gate, umbrales P10):")
        print(f"    density >= {p10_density:.4f}: {pass_density:.1%}")
        print(f"    jaccard >= {p10_jaccard:.4f}: {pass_jaccard:.1%}")
        print(f"    ambos:                    ~{pass_both:.1%}")


def analyze_a3d(df: pd.DataFrame):
    rows = filter_gate_rows(df, "A3D-e100-pilot")
    if rows.empty:
        print("\n[A3D-e100-pilot] No hay filas con dual_gate_applicable=1")
        return

    print(f"\n{'='*60}")
    print(f"A3D-e100-pilot — señales de gate de depósito (n_filas={len(rows)})")
    print(f"{'='*60}")

    cosine = rows["dual_gate_cosine"].dropna().values
    cosine = cosine[cosine >= 0]  # -1 indica primera llamada (bypass)

    percentile_report(cosine, "dual_gate_cosine (smoothed depot duals)")

    instance_col = "instancia" if "instancia" in rows.columns else "instance"
    rows["n"] = rows[instance_col].apply(parse_n)
    print("\n  Cosine por n (mediana | P25):")
    for n_val in sorted(rows["n"].unique()):
        sub = rows[rows["n"] == n_val]["dual_gate_cosine"].dropna()
        sub = sub[sub >= 0].values
        if len(sub) > 0:
            print(f"    n={n_val:3d}: mediana={np.median(sub):.4f}  P25={np.percentile(sub,25):.4f}  n_obs={len(sub)}")

    q25_cosine = np.percentile(cosine, 25) if len(cosine) > 0 else 0.0

    print(f"\n  RECOMENDACION A3D-S:")
    print(f"    stabilized_depot_cosine_threshold = {q25_cosine:.4f}  (Q25 del cosine smoothed observado)")

    if len(cosine) > 0:
        pass_rate = (cosine >= q25_cosine).mean()
        print(f"    Tasa de paso estimada: {pass_rate:.1%}")


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(1)

    results_dir = Path(sys.argv[1])
    if not results_dir.exists():
        print(f"ERROR: directorio no encontrado: {results_dir}")
        sys.exit(1)

    print(f"Cargando eventos desde {results_dir} ...")
    df = load_events(results_dir)
    print(f"Filas totales: {len(df):,}")
    print(f"Columnas: {list(df.columns[-10:])}")

    if "dual_gate_applicable" not in df.columns:
        print("ERROR: columna 'dual_gate_applicable' no encontrada.")
        print("Verifica que el pilot batch se ejecutó con la versión correcta del binario.")
        sys.exit(1)

    analyze_a3c(df)
    analyze_a3d(df)

    print(f"\n{'='*60}")
    print("Próximo paso: actualizar umbrales en configs.cpp para A3C-S y A3D-S")
    print("y ejecutar la campaña confirmatoria con modo 'confirmatory'.")
    print(f"{'='*60}")


if __name__ == "__main__":
    main()
