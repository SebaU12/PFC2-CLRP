#!/usr/bin/env python3

import argparse
import os
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.lines import Line2D
import numpy as np
import pandas as pd

VARIANTS = ["A0", "A1", "A2", "A3"]
SPL_VARIANTS = ["A1", "A2", "A3"]
MASTER_VARIANTS = ["A2", "A3"]
COMPARE_VARIANTS = ["A0", "A1", "A2", "A3", "MA|PM"]
COLORS = {
    "A0": "#7f7f7f",
    "A1": "#9ecae1",
    "A2": "#3182bd",
    "A3": "#08519c",
    "MA|PM": "#cb181d",
}
MARKERS = {
    20: "o",
    50: "s",
    100: "^",
    200: "D",
}
ORIGIN_COLORS = {
    "alns": "#9ecae1",
    "master_iter": "#31a354",
    "master_final": "#f16913",
    "n/a": "#bdbdbd",
}
MA_PM_REFERENCE = {
    50: 31.0,
    100: 99.0,
    200: 202.0,
}


def parse_args_legacy():
    parser = argparse.ArgumentParser()
    parser.add_argument("--dir", default=".", help="Directorio del run con summary.csv")
    parser.add_argument("--out", default=None, help="Directorio base de salida")
    return parser.parse_args()


def ensure_numeric(df, columns):
    for col in columns:
        if col in df.columns:
            df[col] = pd.to_numeric(df[col], errors="coerce")
    return df


def load_summary(run_dir):
    summary_path = run_dir / "summary.csv"
    if not summary_path.exists():
        raise FileNotFoundError(f"No existe {summary_path}")

    df = pd.read_csv(summary_path)
    required = {"instancia", "algoritmo", "n", "m", "costo_final", "cpu_seg", "gap_bks_pct"}
    missing = sorted(required - set(df.columns))
    if missing:
        raise ValueError(f"summary.csv no contiene columnas requeridas: {', '.join(missing)}")

    numeric_cols = [
        "n", "m", "bks", "costo_final", "gap_bks_pct", "cpu_seg",
        "master_lp_time_sec", "master_mip_time_sec", "master_invocations_total",
        "reinyecciones", "active_column_rate", "random_removal_weight",
        "worst_removal_weight", "shaw_removal_weight", "route_removal_weight",
        "depot_closing_weight", "dual_customer_weight", "dual_depot_weight", "pool_prunings",
    ]
    df = ensure_numeric(df, numeric_cols)
    df["instancia"] = df["instancia"].astype(str)
    df["algoritmo"] = df["algoritmo"].astype(str)
    if "best_solution_origin" in df.columns:
        df["best_solution_origin"] = df["best_solution_origin"].fillna("n/a").astype(str)
    else:
        df["best_solution_origin"] = "n/a"
    df["scale"] = df["n"].apply(lambda v: f"n={int(v)}" if pd.notna(v) else "n=?")
    df["group_nm"] = df.apply(
        lambda row: f"n={int(row['n'])}, m={int(row['m'])}" if pd.notna(row["n"]) and pd.notna(row["m"]) else "n=?, m=?",
        axis=1,
    )
    return df


def available_variants(df, wanted):
    present = set(df["algoritmo"].unique())
    return [variant for variant in wanted if variant in present]


def variant_color(variant):
    return COLORS.get(variant, "#444444")


def scales_in(df, minimum=None):
    values = sorted(int(v) for v in df["n"].dropna().unique())
    if minimum is not None:
        values = [v for v in values if v >= minimum]
    return values


def grouped_mean(df, by_cols, value_col):
    return df.groupby(by_cols, as_index=False)[value_col].mean()


def add_bar_labels(ax, bars, fmt="{:.2f}", fontsize=8, rotation=0):
    for bar in bars:
        height = bar.get_height()
        if pd.isna(height) or abs(height) < 1e-12:
            continue
        va = "bottom" if height >= 0 else "top"
        offset = 0.01 * max(abs(height), 1.0)
        y = height + offset if height >= 0 else height - offset
        ax.text(
            bar.get_x() + bar.get_width() / 2,
            y,
            fmt.format(height),
            ha="center",
            va=va,
            fontsize=fontsize,
            rotation=rotation,
        )


def mark_best_variants(df):
    work = df.copy()
    best_cost = work.groupby("instancia")["costo_final"].transform("min")
    work["is_best"] = np.isclose(work["costo_final"], best_cost, equal_nan=False)
    return work


def write_csv_and_markdown(df, csv_path, md_path, title):
    df.to_csv(csv_path, index=False)
    with open(md_path, "w", encoding="utf-8") as fh:
        fh.write(f"# {title}\n\n")
        fh.write(dataframe_to_markdown(df))
        fh.write("\n")


def format_cell(value):
    if pd.isna(value):
        return ""
    if isinstance(value, (np.floating, float)):
        return f"{value:.4f}"
    return str(value)


def dataframe_to_markdown(df):
    headers = list(df.columns)
    lines = []
    lines.append("| " + " | ".join(headers) + " |")
    lines.append("| " + " | ".join(["---"] * len(headers)) + " |")
    for _, row in df.iterrows():
        values = [format_cell(row[col]) for col in headers]
        lines.append("| " + " | ".join(values) + " |")
    return "\n".join(lines)


def table1_instance_results(df, tables_dir):
    variants = available_variants(df, VARIANTS)
    base = mark_best_variants(df[df["algoritmo"].isin(variants)]).copy()
    if base.empty:
        print("[INFO] Omitiendo Tabla 1 (sin variantes A0-A3).")
        return

    rows = []
    for (n_val, instancia), group in base.groupby(["n", "instancia"], sort=True):
        first = group.iloc[0]
        row = {
            "n": int(first["n"]),
            "m": int(first["m"]),
            "instancia": instancia,
            "bks": first.get("bks", np.nan),
        }
        for variant in VARIANTS:
            subset = group[group["algoritmo"] == variant]
            if subset.empty:
                row[f"{variant}_costo"] = np.nan
                row[f"{variant}_gap_pct"] = np.nan
                row[f"{variant}_cpu_seg"] = np.nan
                row[f"{variant}_mejor"] = ""
            else:
                item = subset.iloc[0]
                row[f"{variant}_costo"] = item["costo_final"]
                row[f"{variant}_gap_pct"] = item["gap_bks_pct"]
                row[f"{variant}_cpu_seg"] = item["cpu_seg"]
                row[f"{variant}_mejor"] = "*" if bool(item["is_best"]) else ""
        rows.append(row)

    out = pd.DataFrame(rows).sort_values(["n", "m", "instancia"]).reset_index(drop=True)
    csv_path = tables_dir / "table1_resultados_por_instancia.csv"
    out.to_csv(csv_path, index=False)

    md_path = tables_dir / "table1_resultados_por_instancia.md"
    with open(md_path, "w", encoding="utf-8") as fh:
        fh.write("# Tabla 1 - Resultados individuales por instancia y ablacion\n\n")
        for n_val, block in out.groupby("n", sort=True):
            fh.write(f"## n={n_val}\n\n")
            fh.write(dataframe_to_markdown(block.drop(columns=["n"])))
            fh.write("\n\n")

    print(f"Guardado: {csv_path}")
    print(f"Guardado: {md_path}")


def table2_group_summary(df, tables_dir):
    variants = available_variants(df, VARIANTS)
    if not variants:
        print("[INFO] Omitiendo Tabla 2 (sin variantes A0-A3).")
        return None

    base = mark_best_variants(df[df["algoritmo"].isin(variants)]).copy()
    records = []
    for (n_val, m_val), group in base.groupby(["n", "m"], sort=True):
        row = {
            "n": int(n_val),
            "m": int(m_val),
            "grupo": f"n={int(n_val)}, m={int(m_val)}",
            "instancias": int(group["instancia"].nunique()),
        }
        cpu_means = {}
        for variant in VARIANTS:
            subset = group[group["algoritmo"] == variant]
            row[f"gap_{variant}_prom"] = subset["gap_bks_pct"].mean() if not subset.empty else np.nan
            row[f"victorias_{variant}"] = int(subset["is_best"].sum()) if not subset.empty else 0
            cpu_means[variant] = subset["cpu_seg"].mean() if not subset.empty else np.nan
            row[f"cpu_{variant}_prom"] = cpu_means[variant]
        a0_cpu = cpu_means.get("A0", np.nan)
        a3_cpu = cpu_means.get("A3", np.nan)
        row["factor_T_A3_T_A0"] = a3_cpu / a0_cpu if pd.notna(a0_cpu) and a0_cpu > 0 and pd.notna(a3_cpu) else np.nan
        records.append(row)

    out = pd.DataFrame(records).sort_values(["n", "m"]).reset_index(drop=True)
    write_csv_and_markdown(
        out,
        tables_dir / "table2_resumen_por_grupo.csv",
        tables_dir / "table2_resumen_por_grupo.md",
        "Tabla 2 - Resumen agregado por grupo de escala",
    )
    print(f"Guardado: {tables_dir / 'table2_resumen_por_grupo.csv'}")
    print(f"Guardado: {tables_dir / 'table2_resumen_por_grupo.md'}")
    return out


def table3_spl_metrics(df, tables_dir):
    variants = available_variants(df, MASTER_VARIANTS)
    if not variants:
        print("[INFO] Omitiendo Tabla 3 (sin A2/A3).")
        return

    cols = [
        "n", "m", "instancia", "algoritmo", "master_invocations_total", "reinyecciones",
        "best_solution_origin", "active_column_rate", "pool_prunings",
    ]
    out = df[df["algoritmo"].isin(variants)][cols].copy()
    out = out.rename(columns={"algoritmo": "variante"})
    out["tasa_reinyeccion"] = np.where(
        out["master_invocations_total"] > 0,
        out["reinyecciones"] / out["master_invocations_total"],
        np.nan,
    )
    out = out[[
        "n", "m", "instancia", "variante", "master_invocations_total", "reinyecciones",
        "tasa_reinyeccion", "best_solution_origin", "active_column_rate", "pool_prunings",
    ]].sort_values(["n", "m", "instancia", "variante"]).reset_index(drop=True)
    write_csv_and_markdown(
        out,
        tables_dir / "table3_metricas_spl.csv",
        tables_dir / "table3_metricas_spl.md",
        "Tabla 3 - Metricas internas del mecanismo SPL",
    )
    print(f"Guardado: {tables_dir / 'table3_metricas_spl.csv'}")
    print(f"Guardado: {tables_dir / 'table3_metricas_spl.md'}")


def table4_dual_weights(df, tables_dir):
    if "A3" not in set(df["algoritmo"].unique()):
        print("[INFO] Omitiendo Tabla 4 (sin A3).")
        return

    cols = [
        "n", "m", "instancia", "random_removal_weight", "worst_removal_weight",
        "shaw_removal_weight", "route_removal_weight", "depot_closing_weight",
        "dual_customer_weight", "dual_depot_weight",
    ]
    out = df[df["algoritmo"] == "A3"][cols].copy()
    total_dual = out["dual_customer_weight"].fillna(0.0) + out["dual_depot_weight"].fillna(0.0)
    out["dual_customer_share_pct"] = np.where(total_dual > 0, out["dual_customer_weight"] / total_dual * 100.0, np.nan)
    out["dual_depot_share_pct"] = np.where(total_dual > 0, out["dual_depot_weight"] / total_dual * 100.0, np.nan)
    out = out.sort_values(["n", "m", "instancia"]).reset_index(drop=True)
    write_csv_and_markdown(
        out,
        tables_dir / "table4_pesos_duales_a3.csv",
        tables_dir / "table4_pesos_duales_a3.md",
        "Tabla 4 - Pesos adaptativos de los operadores duales en A3",
    )
    print(f"Guardado: {tables_dir / 'table4_pesos_duales_a3.csv'}")
    print(f"Guardado: {tables_dir / 'table4_pesos_duales_a3.md'}")


def finish_plot(fig, path):
    fig.tight_layout()
    fig.savefig(path, dpi=160, bbox_inches="tight")
    print(f"Guardado: {path}")
    plt.close(fig)


def figure1_gap_by_scale(df, plots_dir):
    variants = available_variants(df, COMPARE_VARIANTS)
    data = grouped_mean(df[df["algoritmo"].isin(variants)], ["n", "algoritmo"], "gap_bks_pct")
    if data.empty:
        print("[INFO] Omitiendo Figura 1 (sin datos de gap).")
        return

    panel_scales = [[n for n in scales_in(data) if n <= 50], [n for n in scales_in(data) if n >= 100]]
    panel_titles = ["Instancias pequenas y medianas", "Instancias grandes"]
    fig, axes = plt.subplots(1, 2, figsize=(13, 5.5), sharey=False)

    for ax, scales, title in zip(axes, panel_scales, panel_titles):
        if not scales:
            ax.set_axis_off()
            continue
        x = np.arange(len(scales))
        width = 0.14 if len(variants) >= 5 else 0.18
        for idx, variant in enumerate(variants):
            subset = data[data["algoritmo"] == variant]
            values = [subset[subset["n"] == n_val]["gap_bks_pct"].mean() for n_val in scales]
            offset = (idx - (len(variants) - 1) / 2.0) * width
            bars = ax.bar(x + offset, values, width=width, color=variant_color(variant), label=variant)
            add_bar_labels(ax, bars, fmt="{:.1f}", fontsize=7, rotation=90)

        ax.axhline(0.0, color="#333333", linewidth=0.8)
        ax.set_xticks(x)
        ax.set_xticklabels([f"n={int(n_val)}" for n_val in scales])
        ax.set_ylabel("Gap promedio (%)")
        ax.set_xlabel("Escala")
        ax.set_title(title)
        ax.invert_yaxis()
        ax.grid(axis="y", linestyle=":", alpha=0.4)

    axes[0].legend(ncol=len(variants), loc="upper left")
    fig.suptitle("Figura 1 - Gap promedio por escala y variante", fontsize=13)
    finish_plot(fig, plots_dir / "figure1_gap_promedio_por_escala.png")


def figure2_time_penalty(df, plots_dir):
    variants = [variant for variant in ["A1", "A2", "A3"] if variant in set(df["algoritmo"].unique())]
    if "A0" not in set(df["algoritmo"].unique()) or not variants:
        print("[INFO] Omitiendo Figura 2 (requiere A0 y al menos una variante SPL).")
        return

    mean_cpu = grouped_mean(df[df["algoritmo"].isin(["A0"] + variants)], ["n", "algoritmo"], "cpu_seg")
    pivot = mean_cpu.pivot(index="n", columns="algoritmo", values="cpu_seg").sort_index()
    if "A0" not in pivot.columns:
        print("[INFO] Omitiendo Figura 2 (sin CPU base de A0).")
        return

    scales = [int(v) for v in list(pivot.index) if int(v) >= 50]
    if not scales:
        print("[INFO] Omitiendo Figura 2 (sin escalas >= 50).")
        return
    fig, ax = plt.subplots(figsize=(10, 5.5))
    for variant in variants:
        if variant not in pivot.columns:
            continue
        ratio = (pivot.loc[scales, variant] / pivot.loc[scales, "A0"]).astype(float)
        ax.plot(scales, ratio.values, marker="o", linewidth=2.0, color=variant_color(variant), label=variant)

    ref_x = [n_val for n_val in scales if n_val in MA_PM_REFERENCE]
    ref_y = [MA_PM_REFERENCE[n_val] for n_val in ref_x]
    if ref_x:
        ax.plot(ref_x, ref_y, linestyle="--", linewidth=2.0, color="#cb181d", label="MA|PM paper previo")

    ax.set_xticks(scales)
    ax.set_xticklabels([f"n={int(n_val)}" for n_val in scales])
    ax.set_ylabel("Factor T_variante / T_A0")
    ax.set_xlabel("Escala")
    ax.set_title("Figura 2 - Penalizacion computacional por escala")
    ax.set_yscale("log")
    ax.grid(True, linestyle=":", alpha=0.4)
    ax.legend()
    finish_plot(fig, plots_dir / "figure2_factor_penalizacion_computacional.png")


def figure3_gap_vs_cpu(df, plots_dir):
    variants = available_variants(df, COMPARE_VARIANTS)
    data = df[df["algoritmo"].isin(variants)].copy()
    if data.empty:
        print("[INFO] Omitiendo Figura 3 (sin variantes A0-A3).")
        return

    scales = scales_in(data)
    fig, axes = plt.subplots(2, 2, figsize=(12, 9), sharex=False, sharey=False)
    axes = axes.flatten()
    for ax, n_val in zip(axes, scales):
        chunk = data[data["n"] == n_val]
        for variant in variants:
            subset = chunk[chunk["algoritmo"] == variant]
            if subset.empty:
                continue
            ax.scatter(
                subset["cpu_seg"],
                subset["gap_bks_pct"],
                color=variant_color(variant),
                marker="o",
                s=55,
                alpha=0.85,
                label=variant,
            )
        ax.axhline(0.0, color="#333333", linewidth=0.8)
        ax.set_title(f"n={n_val}")
        ax.set_xlabel("CPU (s)")
        ax.set_ylabel("Gap (%)")
        ax.grid(True, linestyle=":", alpha=0.4)

    for ax in axes[len(scales):]:
        ax.set_axis_off()

    handles = [Line2D([0], [0], marker="o", color="w", label=v, markerfacecolor=variant_color(v), markersize=8)
               for v in variants]
    fig.legend(handles=handles, loc="upper center", ncol=len(variants), title="Variante")
    fig.suptitle("Figura 3 - Gap vs CPU por instancia y escala", fontsize=13, y=0.98)
    finish_plot(fig, plots_dir / "figure3_gap_vs_cpu.png")


def figure4_best_origin(df, plots_dir):
    variants = available_variants(df, SPL_VARIANTS)
    data = df[df["algoritmo"].isin(variants)].copy()
    if data.empty:
        print("[INFO] Omitiendo Figura 4 (sin A1/A2/A3).")
        return

    counts = data.groupby(["n", "algoritmo", "best_solution_origin"]).size().unstack(fill_value=0)
    origins = [origin for origin in ["alns", "master_iter", "master_final", "n/a"] if origin in counts.columns]
    scales = scales_in(data)
    fig, axes = plt.subplots(2, 2, figsize=(12, 9), sharex=False, sharey=True)
    axes = axes.flatten()

    for ax, n_val in zip(axes, scales):
        x = np.arange(len(variants))
        bottom = np.zeros(len(variants))
        for origin in origins:
            values = []
            for variant in variants:
                if (n_val, variant) in counts.index:
                    values.append(float(counts.loc[(n_val, variant)].get(origin, 0)))
                else:
                    values.append(0.0)
            ax.bar(x, values, bottom=bottom, color=ORIGIN_COLORS[origin], label=origin)
            bottom += np.array(values)
        ax.set_xticks(x)
        ax.set_xticklabels(variants)
        ax.set_title(f"n={n_val}")
        ax.set_xlabel("Variante")
        ax.set_ylabel("Numero de instancias")
        ax.grid(axis="y", linestyle=":", alpha=0.4)

    for ax in axes[len(scales):]:
        ax.set_axis_off()

    handles = [Line2D([0], [0], color=ORIGIN_COLORS[o], lw=8, label=o) for o in origins]
    fig.legend(handles=handles, loc="upper center", ncol=len(origins), title="Origen")
    fig.suptitle("Figura 4 - Origen de la mejor solucion por escala", fontsize=13, y=0.98)
    finish_plot(fig, plots_dir / "figure4_origen_mejor_solucion.png")


def figure5_reinjections(df, plots_dir):
    variants = available_variants(df, MASTER_VARIANTS)
    data = df[df["algoritmo"].isin(variants)].copy()
    if data.empty:
        print("[INFO] Omitiendo Figura 5 (sin A2/A3).")
        return

    data["tasa_reinyeccion"] = np.where(
        data["master_invocations_total"] > 0,
        data["reinyecciones"] / data["master_invocations_total"],
        np.nan,
    )
    a0_map = df[df["algoritmo"] == "A0"].set_index("instancia")["costo_final"].to_dict()
    data["impacto_vs_a0"] = data.apply(
        lambda row: (a0_map.get(row["instancia"], np.nan) - row["costo_final"]) if row["reinyecciones"] > 0 else np.nan,
        axis=1,
    )
    rate_group = data.groupby(["n", "algoritmo"], as_index=False)["tasa_reinyeccion"].mean()
    impact_group = data.groupby(["n", "algoritmo"], as_index=False)["impacto_vs_a0"].mean()
    scales = scales_in(data)
    fig, axes = plt.subplots(1, 2, figsize=(13, 5.5))
    width = 0.3
    x = np.arange(len(scales))

    for idx, variant in enumerate(variants):
        rate_subset = rate_group[rate_group["algoritmo"] == variant]
        impact_subset = impact_group[impact_group["algoritmo"] == variant]
        rate_values = [rate_subset[rate_subset["n"] == n_val]["tasa_reinyeccion"].mean() for n_val in scales]
        impact_values = [impact_subset[impact_subset["n"] == n_val]["impacto_vs_a0"].mean() for n_val in scales]
        axes[0].bar(x + (idx - 0.5) * width, rate_values, width=width, color=variant_color(variant), label=variant)
        axes[1].bar(x + (idx - 0.5) * width, impact_values, width=width, color=variant_color(variant), label=variant)

    axes[0].set_xticks(x)
    axes[0].set_xticklabels([f"n={int(n_val)}" for n_val in scales])
    axes[0].set_ylabel("Tasa media de reinyeccion")
    axes[0].set_xlabel("Escala")
    axes[0].set_title("Frecuencia")
    axes[0].grid(axis="y", linestyle=":", alpha=0.4)

    axes[1].set_xticks(x)
    axes[1].set_xticklabels([f"n={int(n_val)}" for n_val in scales])
    axes[1].set_ylabel("Mejora media vs A0 cuando hubo reinyeccion")
    axes[1].set_xlabel("Escala")
    axes[1].set_title("Impacto")
    axes[1].grid(axis="y", linestyle=":", alpha=0.4)

    axes[0].legend(title="Variante")
    fig.suptitle("Figura 5 - Reinyecciones exitosas vs escala", fontsize=13)
    finish_plot(fig, plots_dir / "figure5_reinyecciones_vs_escala.png")


def figure6_dual_weights(df, plots_dir):
    data = df[df["algoritmo"] == "A3"].copy()
    if data.empty:
        print("[INFO] Omitiendo Figura 6 (sin A3).")
        return

    weight_cols = [
        ("random_removal_weight", "Random", "#bdbdbd"),
        ("worst_removal_weight", "Worst", "#969696"),
        ("shaw_removal_weight", "Shaw", "#6baed6"),
        ("route_removal_weight", "Route", "#3182bd"),
        ("depot_closing_weight", "Depot", "#08519c"),
        ("dual_customer_weight", "Dual customer", "#31a354"),
        ("dual_depot_weight", "Dual depot", "#f16913"),
    ]
    total = sum(data[col].fillna(0.0) for col, _, _ in weight_cols)
    for col, _, _ in weight_cols:
        share_col = col.replace("_weight", "_share_pct")
        data[share_col] = np.where(total > 0, data[col].fillna(0.0) / total * 100.0, np.nan)

    share_cols = [col.replace("_weight", "_share_pct") for col, _, _ in weight_cols]
    grouped = data.groupby("n", as_index=False)[share_cols].mean().sort_values("n")
    scales = grouped["n"].tolist()
    x = np.arange(len(scales))
    fig, ax = plt.subplots(figsize=(11, 6))
    bottom = np.zeros(len(scales))
    for (col, label, color), share_col in zip(weight_cols, share_cols):
        values = grouped[share_col].fillna(0.0).to_numpy()
        ax.bar(x, values, bottom=bottom, color=color, label=label)
        bottom += values

    ax.set_xticks(x)
    ax.set_xticklabels([f"n={int(n_val)}" for n_val in scales])
    ax.set_ylim(0, 100)
    ax.set_ylabel("Participacion relativa en la ruleta destructiva (%)")
    ax.set_xlabel("Escala")
    ax.set_title("Figura 6 - Pesos relativos aprendidos de los operadores destructivos")
    ax.grid(axis="y", linestyle=":", alpha=0.4)
    ax.legend(ncol=2)
    finish_plot(fig, plots_dir / "figure6_pesos_duales_vs_escala.png")


def figure7_active_columns(df, plots_dir):
    variants = available_variants(df, MASTER_VARIANTS)
    data = df[df["algoritmo"].isin(variants)].copy()
    if data.empty:
        print("[INFO] Omitiendo Figura 7 (sin A2/A3).")
        return

    grouped = grouped_mean(data, ["n", "algoritmo"], "active_column_rate")
    scales = scales_in(grouped)
    x = np.arange(len(scales))
    width = 0.3
    fig, ax = plt.subplots(figsize=(10, 5.5))
    for idx, variant in enumerate(variants):
        subset = grouped[grouped["algoritmo"] == variant]
        values = [subset[subset["n"] == n_val]["active_column_rate"].mean() for n_val in scales]
        bars = ax.bar(x + (idx - 0.5) * width, values, width=width, color=variant_color(variant), label=variant)
        add_bar_labels(ax, bars, fmt="{:.3f}", fontsize=8, rotation=90)

    ax.set_xticks(x)
    ax.set_xticklabels([f"n={int(n_val)}" for n_val in scales])
    ax.set_ylim(0.0, 0.20)
    ax.set_ylabel("Fraccion de columnas activas en solucion final")
    ax.set_xlabel("Escala")
    ax.set_title("Figura 7 - Active column rate vs escala")
    ax.grid(axis="y", linestyle=":", alpha=0.4)
    ax.legend()
    finish_plot(fig, plots_dir / "figure7_active_column_rate_vs_escala.png")


def figure8_time_breakdown(df, plots_dir):
    variants = available_variants(df, VARIANTS)
    data = df[df["algoritmo"].isin(variants)].copy()
    if data.empty:
        print("[INFO] Omitiendo Figura 8 (sin variantes A0-A3).")
        return

    data["lp_time_total"] = data.get("master_lp_time_sec", 0.0).fillna(0.0)
    data["mip_time_total"] = data.get("master_mip_time_sec", 0.0).fillna(0.0)
    data["alns_time"] = (data["cpu_seg"] - data["lp_time_total"] - data["mip_time_total"]).clip(lower=0.0)
    grouped = data.groupby(["n", "algoritmo"], as_index=False)[["alns_time", "lp_time_total", "mip_time_total"]].mean()
    grouped = grouped.sort_values(["n", "algoritmo"])
    panel_specs = [("n=20", [20]), ("n>=50", [n for n in scales_in(grouped) if n >= 50])]
    fig, axes = plt.subplots(1, 2, figsize=(14, 6), sharey=False)
    legend_ax = None
    for ax, (title, scale_list) in zip(axes, panel_specs):
        panel = grouped[grouped["n"].isin(scale_list)].copy()
        if panel.empty:
            ax.set_axis_off()
            continue
        if legend_ax is None:
            legend_ax = ax
        labels = [f"n={int(row.n)}\n{row.algoritmo}" for row in panel.itertuples()]
        x = np.arange(len(labels))
        ax.bar(x, panel["alns_time"], color="#9ecae1", label="ALNS puro")
        ax.bar(x, panel["lp_time_total"], bottom=panel["alns_time"], color="#31a354", label="LP total")
        ax.bar(
            x,
            panel["mip_time_total"],
            bottom=panel["alns_time"] + panel["lp_time_total"],
            color="#f16913",
            label="MIP total",
        )
        ax.set_xticks(x)
        ax.set_xticklabels(labels)
        ax.set_title(title)
        ax.set_xlabel("Escala y variante")
        ax.set_ylabel("Tiempo promedio (s)")
        ax.set_yscale("log")
        ax.grid(axis="y", linestyle=":", alpha=0.4)

    if legend_ax is not None:
        legend_ax.legend()
    fig.suptitle("Figura 8 - Descomposicion del tiempo", fontsize=13)
    finish_plot(fig, plots_dir / "figure8_descomposicion_tiempo.png")


def main_legacy():
    args = parse_args_legacy()  # noqa: F821 – defined above
    run_dir = Path(args.dir).resolve()
    out_root = Path(args.out).resolve() if args.out else run_dir
    plots_dir = out_root / "plots"
    tables_dir = out_root / "tables"
    plots_dir.mkdir(parents=True, exist_ok=True)
    tables_dir.mkdir(parents=True, exist_ok=True)

    df = load_summary(run_dir)
    print(f"Instancias leidas: {df['instancia'].nunique()}")
    print(f"Algoritmos presentes: {sorted(df['algoritmo'].unique())}")

    table1_instance_results(df, tables_dir)
    table2_group_summary(df, tables_dir)
    table3_spl_metrics(df, tables_dir)
    table4_dual_weights(df, tables_dir)

    figure1_gap_by_scale(df, plots_dir)
    figure2_time_penalty(df, plots_dir)
    figure3_gap_vs_cpu(df, plots_dir)
    figure4_best_origin(df, plots_dir)
    figure5_reinjections(df, plots_dir)
    figure6_dual_weights(df, plots_dir)
    figure7_active_columns(df, plots_dir)
    figure8_time_breakdown(df, plots_dir)


# ─────────────────────────────────────────────────────────────────────────────
# Paper figure / table system  (subcommand mode)
# ─────────────────────────────────────────────────────────────────────────────

ANALYSIS_FAMILIES = {
    "legacy_ablation": {
        "variants": ["A0", "A1", "A2", "A2R", "A3C", "A3D", "A3CD", "MA|PM"],
        "baseline": "A0",
        "highlights": ["A0", "A2", "A3D", "A3CD", "MA|PM"],
        "dual_variants": ["A3C", "A3D", "A3CD"],
    },
    "main_ablation": {
        "variants": ["A0", "A1", "A2", "A2R", "A3C", "A3D-e100", "A3X-RC", "A2-DR-03", "MA|PM"],
        "baseline": "A0",
        "highlights": ["A0", "A1", "A2", "A3D-e100", "A2-DR-03", "MA|PM"],
        "dual_variants": ["A3C", "A3D-e100", "A3X-RC", "A2-DR-03"],
    },
    "eta_sweep": {
        "variants": ["A3D-dec", "A3D-e25", "A3D-e50", "A3D-e75", "A3D-e100"],
        "baseline": "A3D-dec",
        "highlights": ["A3D-dec", "A3D-e75", "A3D-e100"],
        "dual_variants": ["A3D-dec", "A3D-e25", "A3D-e50", "A3D-e75", "A3D-e100"],
    },
    "dual_repair": {
        "variants": ["A2", "A2-DR-01", "A2-DR-03", "A2-DR-05", "A2-DR-07"],
        "baseline": "A2",
        "highlights": ["A2", "A2-DR-03"],
        "dual_variants": ["A2-DR-01", "A2-DR-03", "A2-DR-05", "A2-DR-07"],
    },
    "reduced_cost_destroy": {
        "variants": ["A2", "A3C", "A3X-RC", "A3X-RC2"],
        "baseline": "A2",
        "highlights": ["A2", "A3C", "A3X-RC", "A3X-RC2"],
        "dual_variants": ["A3C", "A3X-RC", "A3X-RC2"],
    },
    "depot_dual": {
        "variants": ["A2", "A3D", "A3D*", "A3D-dec", "A3D-e75", "A3D-e100"],
        "baseline": "A2",
        "highlights": ["A2", "A3D", "A3D-e100"],
        "dual_variants": ["A3D", "A3D*", "A3D-dec", "A3D-e75", "A3D-e100"],
    },
}
DEFAULT_FAMILY = "legacy_ablation"
PAPER_VARIANTS = ANALYSIS_FAMILIES[DEFAULT_FAMILY]["variants"]
PAPER_COLORS = {
    "A0":    "#999999",
    "A1":    "#56B4E9",
    "A2":    "#0072B2",
    "A2R":   "#009E73",
    "A3C":   "#F0E442",
    "A3D":   "#E69F00",
    "A3D*":  "#C76A00",
    "A3D-dec": "#C76A00",
    "A3D-e25": "#F7C97F",
    "A3D-e50": "#F3B45F",
    "A3D-e75": "#EC9630",
    "A3D-e100": "#D97904",
    "A3CD":  "#D55E00",
    "A3X-RC": "#8C564B",
    "A3X-RC2": "#6B3E2E",
    "A2-DR-01": "#66C2A5",
    "A2-DR-03": "#2CA25F",
    "A2-DR-05": "#238B45",
    "A2-DR-07": "#005824",
    "MA|PM": "#CC79A7",
}
_MPLSTYLE = Path(__file__).parent / "paper_style.mplstyle"

TIMER_CATEGORIES = {
    "search":  ["time_destroy_pct", "time_repair_pct", "time_acceptance_pct"],
    "local_s": ["time_local_search_pct"],
    "pool":    ["time_pool_insert_pct", "time_pool_prune_pct", "time_dual_scoring_pct"],
    "master":  ["time_master_build_pct", "time_master_lp_pct", "time_master_mip_pct", "time_master_decode_pct"],
    "valid":   ["time_validation_pct"],
    "other":   ["other_pct"],
}
CATEGORY_COLORS = {
    "search":  "#56B4E9",
    "local_s": "#009E73",
    "pool":    "#E69F00",
    "master":  "#D55E00",
    "valid":   "#CC79A7",
    "other":   "#999999",
}


def _apply_style():
    if _MPLSTYLE.exists():
        plt.style.use(str(_MPLSTYLE))
    from cycler import cycler
    plt.rcParams["axes.prop_cycle"] = cycler(color=[
        "#0072B2", "#E69F00", "#009E73", "#CC79A7",
        "#56B4E9", "#D55E00", "#F0E442", "#999999",
    ])


def require_csv(path: Path) -> pd.DataFrame:
    if not path.exists():
        raise FileNotFoundError(
            f"Required CSV not found: {path}\n"
            "Run the corresponding analysis script first."
        )
    return pd.read_csv(path)


def infer_family_from_analysis(analysis_dir: Path) -> str:
    deltas_path = analysis_dir / "ablation_deltas.csv"
    if not deltas_path.exists():
        return DEFAULT_FAMILY
    df = pd.read_csv(deltas_path)
    present = set(df["algorithm"].astype(str).unique()) if "algorithm" in df.columns else set()
    scored = []
    for name, spec in ANALYSIS_FAMILIES.items():
        overlap = len(present & set(spec["variants"]))
        if overlap > 0:
            scored.append((overlap, len(spec["variants"]), name))
    if not scored:
        return DEFAULT_FAMILY
    scored.sort(key=lambda item: (item[0], -item[1]), reverse=True)
    return scored[0][2]


def family_spec(family: str) -> dict:
    return ANALYSIS_FAMILIES.get(family, ANALYSIS_FAMILIES[DEFAULT_FAMILY])


def family_variants_from_df(df: pd.DataFrame, family: str) -> list[str]:
    spec = family_spec(family)
    present = set(df["algorithm"].astype(str).unique())
    ordered = [v for v in spec["variants"] if v in present]
    extras = [v for v in sorted(present) if v not in ordered]
    return ordered + extras


def family_highlights_from_df(df: pd.DataFrame, family: str) -> list[str]:
    spec = family_spec(family)
    present = set(df["algorithm"].astype(str).unique())
    highlights = [v for v in spec.get("highlights", []) if v in present]
    return highlights or family_variants_from_df(df, family)


def save_fig(fig, figures_dir: Path, stem: str):
    figures_dir.mkdir(parents=True, exist_ok=True)
    for ext in ("pdf", "png"):
        p = figures_dir / f"{stem}.{ext}"
        fig.savefig(p)
        print(f"  Saved: {p}")
    plt.close(fig)


# ── Figure 1: Ablation bar chart ──────────────────────────────────────────────

def _fig1_ablation_common(df: pd.DataFrame, figures_dir: Path, family: str, stem: str, caption_suffix: str):
    _apply_style()
    df = df.rename(columns={"instancia": "instance", "algoritmo": "algorithm"})
    if "delta_vs_baseline" in df.columns:
        delta_col = "delta_vs_baseline"
    elif "median_delta_vs_baseline" in df.columns:
        delta_col = "median_delta_vs_baseline"
    elif "delta_vs_A0" in df.columns:
        delta_col = "delta_vs_A0"
    else:
        delta_col = ""
    if delta_col not in df.columns:
        print(f"WARN: no delta-vs-baseline column found; skipping {stem}")
        return

    variants = [a for a in family_variants_from_df(df, family) if a in df["algorithm"].unique()]
    baseline = family_spec(family)["baseline"]
    variants = [a for a in variants if a != baseline]
    data = [df[df["algorithm"] == a][delta_col].dropna().values for a in variants]

    fig, ax = plt.subplots(figsize=(3.46, 2.60))
    y = np.arange(len(variants))

    bp = ax.boxplot(data, vert=False, positions=y, widths=0.5, patch_artist=True,
                    medianprops={"color": "black", "linewidth": 1.2},
                    whiskerprops={"linewidth": 0.8},
                    capprops={"linewidth": 0.8},
                    flierprops={"marker": ".", "markersize": 2, "alpha": 0.4})
    for patch, alg in zip(bp["boxes"], variants):
        patch.set_facecolor(PAPER_COLORS.get(alg, "#999999"))
        patch.set_alpha(0.7)

    rng = np.random.default_rng(0)
    for i, (alg, vals) in enumerate(zip(variants, data)):
        jitter = rng.uniform(-0.18, 0.18, size=len(vals))
        ax.scatter(vals, i + jitter, s=4, alpha=0.5,
                   color=PAPER_COLORS.get(alg, "#999999"), zorder=3)

    ax.axvline(0, color="#333333", linewidth=0.8, linestyle="--")
    ax.set_yticks(y)
    ax.set_yticklabels(variants)
    ax.set_xlabel(rf"Paired cost difference vs. {baseline}, $\Delta_{{a,{baseline}}}$ (%)")
    ax.invert_yaxis()
    fig.tight_layout()
    save_fig(fig, figures_dir, stem)
    _write_caption(
        figures_dir,
        stem,
        f"Preliminary paired results for the selected family using {baseline} as baseline. Negative values indicate improvement over {baseline}. {caption_suffix}"
    )


def fig1_ablation_bar(analysis_dir: Path, figures_dir: Path, family: str):
    path = analysis_dir / "ablation_deltas_by_instance.csv"
    if not path.exists():
        print("WARN: ablation_deltas_by_instance.csv not found; skipping fig1")
        return
    df = pd.read_csv(path)
    _fig1_ablation_common(
        df,
        figures_dir,
        family,
        "fig1_ablation_bar",
        "Each point and boxplot summary is based on one instance-level paired value obtained by aggregating the three seeds."
    )


def fig1_ablation_bar_runs(analysis_dir: Path, figures_dir: Path, family: str):
    path = analysis_dir / "ablation_deltas.csv"
    if not path.exists():
        print("WARN: ablation_deltas.csv not found; skipping fig1_runs")
        return
    df = pd.read_csv(path)
    _fig1_ablation_common(
        df,
        figures_dir,
        family,
        "fig1_ablation_bar_runs",
        "Colored points represent individual runs, while boxplots summarize the run-level paired distribution."
    )


# ── Figure 2: Convergence profiles ───────────────────────────────────────────

def fig2_convergence(analysis_dir: Path, figures_dir: Path, family: str):
    _apply_style()
    df = require_csv(analysis_dir / "convergence_delta_a0.csv")
    present = [a for a in family_highlights_from_df(df, family) if a in df["algorithm"].unique()] or sorted(df["algorithm"].unique())

    fig, ax = plt.subplots(figsize=(3.46, 2.60))
    baseline = family_spec(family)["baseline"]
    for alg in present:
        sub = df[df["algorithm"] == alg].sort_values("checkpoint_time")
        color = PAPER_COLORS.get(alg, "#444444")
        if alg == baseline:
            ax.plot(sub["checkpoint_time"], np.zeros(len(sub)), marker="o", markersize=3,
                    color=color, label=alg)
            continue
        ax.plot(sub["checkpoint_time"], sub["median_delta_a0"], marker="o", markersize=3,
                color=color, label=alg)
        if "p25_delta_a0" in sub.columns and "p75_delta_a0" in sub.columns:
                ax.fill_between(sub["checkpoint_time"],
                                sub["p25_delta_a0"],
                                sub["p75_delta_a0"],
                                alpha=0.10, color=color)
    ax.set_xscale("log")
    ax.set_xlabel("Wall-clock time (s)")
    ax.set_ylabel(f"Median paired cost\ndifference vs. {baseline} (%)")
    ax.legend(fontsize=6, loc="upper left")
    fig.tight_layout()
    save_fig(fig, figures_dir, "fig2_convergence")
    _write_caption(
        figures_dir,
        "fig2_convergence",
        f"Preliminary paired convergence profile over wall-clock time using {baseline} as baseline. The baseline is fixed analytically at zero, and each other line shows the median paired cost difference against {baseline} at the same checkpoint. Shaded bands represent the interquartile range (P25-P75), not confidence intervals."
    )


# ── Figure 3: TTT empirical CDF ───────────────────────────────────────────────

def fig3_ttt_ecdf(analysis_dir: Path, figures_dir: Path, family: str):
    _apply_style()
    df = require_csv(analysis_dir / "ttt_raw.csv")
    col = next((c for c in ("ttt_1_0pct", "ttt_1pct") if c in df.columns), None)
    if col is None:
        col = next((c for c in df.columns if c.startswith("ttt_")), None)
    if col is None:
        print("WARN: no TTT column found in ttt_raw.csv; skipping fig3")
        return

    present = [a for a in family_highlights_from_df(df, family) if a in df["algorithm"].unique()] or sorted(df["algorithm"].unique())
    TIME_LIMIT = 30.0

    fig, ax = plt.subplots(figsize=(3.46, 2.60))
    for alg in present:
        sub = df[df["algorithm"] == alg][col]
        reached = np.sort(sub.dropna().values)
        n_total = len(sub)
        color = PAPER_COLORS.get(alg, "#444444")
        if len(reached) > 0:
            # extend to time limit so the plateau is visible
            xs = np.concatenate([reached, [TIME_LIMIT]])
            cdf_y = np.arange(1, len(reached) + 1) / n_total
            ys = np.concatenate([cdf_y, [cdf_y[-1]]])
            ax.step(xs, ys, where="post", color=color, label=alg)
        else:
            ax.step([0, TIME_LIMIT], [0, 0], where="post", color=color, label=alg)

    ax.axvline(TIME_LIMIT, color="#888888", linewidth=0.8, linestyle=":", label=f"limit ({TIME_LIMIT:.0f}s)")
    ax.set_xlabel("Time to target (s, $\\delta$=1%)")
    ax.set_ylabel("Fraction of runs")
    ax.set_xlim(0, TIME_LIMIT * 1.05)
    ax.set_ylim(0, 1.05)
    ax.legend(fontsize=6, loc="upper left", bbox_to_anchor=(1.02, 1.0), borderaxespad=0.0)
    fig.tight_layout()
    save_fig(fig, figures_dir, "fig3_ttt_ecdf")
    _write_caption(
        figures_dir,
        "fig3_ttt_ecdf",
        "Preliminary empirical CDF of time-to-target. Each upward step corresponds to one successful run out of 18 in this n=200 campaign. Runs that did not reach the target before 30 s remain censored and are not assigned artificial completion times."
    )


# ── Figure 4: Master contribution box plot ────────────────────────────────────

def fig4_master_contribution(analysis_dir: Path, figures_dir: Path, family: str):
    _apply_style()
    master_analysis_path = analysis_dir / "master_analysis.csv"
    trigger_path = analysis_dir / "master_trigger_summary.csv"
    recomb_path = analysis_dir / "master_recombination_summary.csv"
    snapshot_path = analysis_dir / "master_snapshot_pool_summary.csv"
    if not master_analysis_path.exists() and trigger_path.exists() and recomb_path.exists() and snapshot_path.exists():
        trig = require_csv(trigger_path)
        recomb = require_csv(recomb_path)
        snap = require_csv(snapshot_path)
        present = [a for a in family_variants_from_df(trig, family) if a in trig["algorithm"].unique()]
        if not present:
            print("WARN: SPL variants missing in master_trigger_summary; skipping fig4")
            return
        trig = trig[trig["reason"].isin(["periodic", "stagnation"])].copy()
        fig, axes = plt.subplots(1, 2, figsize=(6.9, 2.7))
        x = np.arange(len(present))
        width = 0.34
        for idx, reason in enumerate(["periodic", "stagnation"]):
            subset = trig[trig["reason"] == reason].set_index("algorithm")
            vals = [float(subset.loc[a]["trigger_useful_immediate"]) if a in subset.index else 0.0 for a in present]
            axes[0].bar(x + (idx - 0.5) * width, vals, width=width,
                        label=reason, color="#4C78A8" if reason == "periodic" else "#F58518")
        axes[0].set_xticks(x)
        axes[0].set_xticklabels(present, rotation=25, ha="right")
        axes[0].set_ylabel("Immediate useful-call rate")
        axes[0].set_title("Trigger utility")
        axes[0].grid(axis="y", linestyle=":", alpha=0.4)
        axes[0].legend(fontsize=7)

        recomb_sub = recomb[recomb["reason"] == "periodic"].set_index("algorithm")
        snap_sub = snap.groupby("algorithm", as_index=False).mean(numeric_only=True).set_index("algorithm")
        multi_parent = [float(recomb_sub.loc[a]["selected_multi_parent_route_rate"]) if a in recomb_sub.index else 0.0 for a in present]
        discard = [float(snap_sub.loc[a]["snapshot_nominal_pool_discarded_pct"]) / 100.0 if a in snap_sub.index else 0.0 for a in present]
        axes[1].bar(x - width / 2, multi_parent, width=width, color="#54A24B", label="multi-parent route rate")
        axes[1].bar(x + width / 2, discard, width=width, color="#B279A2", label="snapshot discarded share")
        axes[1].set_xticks(x)
        axes[1].set_xticklabels(present, rotation=25, ha="right")
        axes[1].set_ylabel("Rate")
        axes[1].set_title("Recombination and filtering")
        axes[1].grid(axis="y", linestyle=":", alpha=0.4)
        axes[1].legend(fontsize=7)
        fig.tight_layout()
        save_fig(fig, figures_dir, "fig4_master_contribution")
        _write_caption(
            figures_dir,
            "fig4_master_contribution",
            "Master-call behaviour reconstructed from per-call JSON payloads. Left: immediate utility rate of periodic versus stagnation-triggered calls, where useful means reinjection or an immediate new global best. Right: estimated recombination strength via the share of selected routes supported by multiple parent states, contrasted with the fraction of the pool discarded by the nominal 256-column snapshot cap."
        )
        return

    df = require_csv(master_analysis_path)
    outcomes_path = analysis_dir / "master_outcomes.csv"
    outcomes = require_csv(outcomes_path) if outcomes_path.exists() else pd.DataFrame()
    present = [a for a in family_variants_from_df(df, family) if a in df["algorithm"].unique()]
    gain_col = "mean_master_gain_validated_pct" if "mean_master_gain_validated_pct" in df.columns else "mean_delta_master_pct"
    if not present or gain_col not in df.columns:
        print("WARN: SPL variants or delta column missing; skipping fig4")
        return

    sign = 1.0 if gain_col == "mean_master_gain_validated_pct" else -1.0
    data = [(sign * df[df["algorithm"] == a][gain_col].dropna()).values for a in present]
    colors = [PAPER_COLORS.get(a, "#444444") for a in present]

    fig, ax = plt.subplots(figsize=(3.46, 2.60))
    bp = ax.boxplot(data, patch_artist=True, notch=False,
                    medianprops={"color": "black", "linewidth": 1.2})
    for patch, color in zip(bp["boxes"], colors):
        patch.set_facecolor(color)
        patch.set_alpha(0.7)
    rng = np.random.default_rng(0)
    for i, vals in enumerate(data):
        jx = rng.uniform(-0.15, 0.15, len(vals)) + i + 1
        ax.scatter(jx, vals, s=8, alpha=0.4, color=colors[i], zorder=3)
    ax.axhline(0, color="#333333", linewidth=0.8, linestyle="--")
    ax.set_xticks(range(1, len(present) + 1))
    ax.set_xticklabels(present, rotation=25, ha="right")
    ax.set_ylabel("Master-induced gain (%)")
    ymax = max((np.nanmax(vals) if len(vals) else 0.0) for vals in data)
    ymin = min((np.nanmin(vals) if len(vals) else 0.0) for vals in data)
    ax.text(len(present) + 0.35, max(0.02, ymax * 0.9 if ymax > 0 else 0.02), "better", fontsize=7, ha="left", va="center")
    ax.text(len(present) + 0.35, min(-0.02, ymin * 0.9 if ymin < 0 else -0.02), "worse", fontsize=7, ha="left", va="center")
    fig.tight_layout()
    save_fig(fig, figures_dir, "fig4_master_contribution")
    _write_caption(
        figures_dir,
        "fig4_master_contribution",
        "Preliminary distribution of master-induced gain after validation/cleanup. Positive values indicate improvement and negative values indicate deterioration. Jittered points represent per-instance aggregates."
    )

    if not outcomes.empty:
        order = [a for a in present if a in outcomes["algorithm"].unique()]
        if order:
            x = np.arange(len(order))
            changed = [float(outcomes[outcomes["algorithm"] == a]["changed_rate"].iloc[0]) for a in order]
            improved = [float(outcomes[outcomes["algorithm"] == a]["improved_current_rate"].iloc[0]) for a in order]
            reinj = [float(outcomes[outcomes["algorithm"] == a]["reinserted_rate"].iloc[0]) for a in order]
            gb = [float(outcomes[outcomes["algorithm"] == a]["improved_global_rate"].iloc[0]) for a in order]
            fig2, ax2 = plt.subplots(figsize=(4.8, 2.8))
            width = 0.18
            ax2.bar(x - 1.5 * width, changed, width, label="changed", color="#7F7F7F")
            ax2.bar(x - 0.5 * width, improved, width, label="improved current", color="#56B4E9")
            ax2.bar(x + 0.5 * width, reinj, width, label="reinserted", color="#E69F00")
            ax2.bar(x + 1.5 * width, gb, width, label="global best", color="#009E73")
            ax2.set_xticks(x)
            ax2.set_xticklabels(order, rotation=25, ha="right")
            ax2.set_ylabel("Rate")
            ax2.set_title("Master outcome decomposition", fontsize=11, y=1.08, pad=0)
            ax2.legend(fontsize=6, loc="center left", bbox_to_anchor=(1.01, 0.5), ncol=1, borderaxespad=0.0)
            fig2.tight_layout(rect=(0, 0, 0.84, 0.92))
            save_fig(fig2, figures_dir, "fig4b_master_outcomes")
            _write_caption(
                figures_dir,
                "fig4b_master_outcomes",
                "Preliminary decomposition of master outcomes. Changed indicates that the decoded master solution differs from the pre-master incumbent; improved current indicates validated improvement; reinserted indicates that the master solution was accepted back into the trajectory; global best indicates a new incumbent global best."
            )


# ── Figure 5: Time decomposition stacked bar ──────────────────────────────────

def fig5_time_decomposition(analysis_dir: Path, figures_dir: Path, family: str):
    _apply_style()
    df = require_csv(analysis_dir / "time_decomposition_summary.csv")
    order = family_variants_from_df(df, family) or list(df["algorithm"].unique())
    df = df.set_index("algorithm").reindex(order).reset_index()

    fig, ax = plt.subplots(figsize=(3.46, 2.60))
    x = np.arange(len(order))
    bottom = np.zeros(len(order))
    search_vals = df[[c for c in ["time_destroy_pct", "time_repair_pct", "time_local_search_pct", "time_acceptance_pct"] if c in df.columns]].sum(axis=1).fillna(0).values
    pool_vals = df[[c for c in ["time_pool_insert_pct", "time_pool_prune_pct", "time_dual_scoring_pct"] if c in df.columns]].sum(axis=1).fillna(0).values
    master_vals = df[[c for c in ["time_master_build_pct", "time_master_lp_pct", "time_master_mip_pct", "time_master_decode_pct"] if c in df.columns]].sum(axis=1).fillna(0).values
    closure_vals = df["closure_error_pct"].fillna(0).values if "closure_error_pct" in df.columns else np.zeros(len(df))

    stacks = [
        ("search", search_vals, CATEGORY_COLORS["search"]),
        ("pool", pool_vals, CATEGORY_COLORS["pool"]),
        ("master", master_vals, CATEGORY_COLORS["master"]),
        ("unaccounted time", closure_vals, "#BDBDBD"),
    ]
    for label, values, color in stacks:
        ax.bar(x, values, bottom=bottom, label=label, color=color, width=0.6)
        bottom += values
    ax.set_xticks(x)
    ax.set_xticklabels(order, rotation=20, ha="right")
    ax.set_ylabel("% of wall-clock time")
    ax.set_ylim(0, 102)
    ax.legend(fontsize=6, loc="upper center", bbox_to_anchor=(0.5, 1.22), ncol=3)
    fig.tight_layout(rect=(0, 0, 1, 0.93))
    save_fig(fig, figures_dir, "fig5_time_decomposition")
    _write_caption(
        figures_dir,
        "fig5_time_decomposition",
        "Percentage wall-clock breakdown by module. Search aggregates destroy, repair, local search and acceptance; pool aggregates insertion, pruning and dual scoring; master aggregates build, LP, MIP and decode; the final segment reports the fraction of wall-clock time not captured by the current instrumentation (unaccounted time)."
    )


# ── Figure 6: Dual evolution ──────────────────────────────────────────────────

def fig6_dual_evolution(analysis_dir: Path, figures_dir: Path, family: str):
    _apply_style()
    df = require_csv(analysis_dir / "dual_evolution.csv")
    variants = [a for a in family_spec(family).get("dual_variants", []) if a in df["algorithm"].unique()]
    if not variants:
        print("WARN: no dual variants in dual_evolution.csv; skipping fig6")
        return

    fig, axes = plt.subplots(1, 2, figsize=(7.0, 2.8), sharex=True)
    customer_med = "dual_customer_mag_norm_median" if "dual_customer_mag_norm_median" in df.columns else "dual_customer_mag_median"
    customer_p25 = "dual_customer_mag_norm_p25" if "dual_customer_mag_norm_p25" in df.columns else "dual_customer_mag_p25"
    customer_p75 = "dual_customer_mag_norm_p75" if "dual_customer_mag_norm_p75" in df.columns else "dual_customer_mag_p75"
    depot_med = "dual_depot_mag_norm_median" if "dual_depot_mag_norm_median" in df.columns else "dual_depot_mag_median"
    depot_p25 = "dual_depot_mag_norm_p25" if "dual_depot_mag_norm_p25" in df.columns else "dual_depot_mag_p25"
    depot_p75 = "dual_depot_mag_norm_p75" if "dual_depot_mag_norm_p75" in df.columns else "dual_depot_mag_p75"
    metrics = [
        (customer_med, customer_p25, customer_p75, "Customer dual magnitude"),
        (depot_med, depot_p25, depot_p75, "Depot dual magnitude"),
    ]

    for ax, (col_med, col_p25, col_p75, title) in zip(axes, metrics):
        for alg in variants:
            sub = df[df["algorithm"] == alg].sort_values("call_bin")
            if col_med not in sub.columns:
                continue
            x = sub["call_bin"]
            y = sub[col_med]
            color = PAPER_COLORS.get(alg, "#444444")
            ax.plot(x, y, marker="o", markersize=3, color=color, label=alg)
            if col_p25 in sub.columns and col_p75 in sub.columns:
                ax.fill_between(x, sub[col_p25], sub[col_p75], alpha=0.08, color=color)
        ax.set_title(title)
        ax.set_xlabel("Normalized master-call progress bin")
        ax.grid(True, alpha=0.3)

    axes[0].set_ylabel("Normalized dual magnitude")
    handles, labels = axes[0].get_legend_handles_labels()
    if handles:
        fig.legend(handles, labels, loc="upper center", ncol=len(labels), fontsize=7)
    fig.tight_layout(rect=(0, 0, 1, 0.92))
    save_fig(fig, figures_dir, "fig6_dual_evolution")
    _write_caption(
        figures_dir,
        "fig6_dual_evolution",
        "Evolution of dual magnitude across normalized master-call progress. The plotted quantity is the median normalized absolute dual magnitude, aggregated after instance-wise normalization. For customers, normalization uses the median absolute magnitude within each instance. For depots, normalization uses the maximum absolute magnitude within each instance. Shaded bands represent the interquartile range (P25-P75). This figure describes magnitude only, not the utility or discriminative power of the signal."
    )


# ── Figure 7: Dual-guided operator utility ───────────────────────────────────

def fig7_operator_utility(analysis_dir: Path, figures_dir: Path, family: str):
    _apply_style()
    df = require_csv(analysis_dir / "operator_utility.csv")
    variants = [a for a in family_spec(family).get("dual_variants", []) if a in df["algorithm"].unique()]
    if not variants:
        print("WARN: no variants in operator_utility.csv; skipping fig7")
        return

    fig, axes = plt.subplots(1, 2, figsize=(7.6, 3.2))
    x = np.arange(len(variants))
    width = 0.35

    # Panel A: improvement rates
    dg_rate = [float(df[df["algorithm"] == a]["dg_improvement_rate"].iloc[0]) if not df[df["algorithm"] == a].empty else np.nan for a in variants]
    cv_rate = [float(df[df["algorithm"] == a]["cv_improvement_rate"].iloc[0]) if not df[df["algorithm"] == a].empty else np.nan for a in variants]
    dg_n = [int(df[df["algorithm"] == a]["dg_calls"].iloc[0]) if not df[df["algorithm"] == a].empty and "dg_calls" in df.columns else 0 for a in variants]
    cv_n = [int(df[df["algorithm"] == a]["cv_calls"].iloc[0]) if not df[df["algorithm"] == a].empty and "cv_calls" in df.columns else 0 for a in variants]
    axes[0].bar(x - width/2, dg_rate, width, label="dual-guided", color="#D55E00")
    axes[0].bar(x + width/2, cv_rate, width, label="conventional", color="#56B4E9")
    axes[0].set_xticks(x)
    axes[0].set_xticklabels(variants)
    axes[0].set_ylabel("Improvement rate")
    axes[0].set_title("Current-solution improvement", fontsize=11, pad=30)
    handles, labels = axes[0].get_legend_handles_labels()
    if handles:
        fig.legend(handles, labels, loc="upper center", bbox_to_anchor=(0.5, 0.97), ncol=2, fontsize=7)
    for i, (n_dg, n_cv, y_dg, y_cv) in enumerate(zip(dg_n, cv_n, dg_rate, cv_rate)):
        if not np.isnan(y_dg):
            axes[0].text(i - width/2, y_dg + 0.038, f"n={n_dg/1000:.1f}k" if n_dg >= 1000 else f"n={n_dg}", ha="center", va="bottom", fontsize=6)
        else:
            axes[0].text(i - width/2, 0.01, "N/A", ha="center", va="bottom", fontsize=6)
        if not np.isnan(y_cv):
            axes[0].text(i + width/2, y_cv + 0.038, f"n={n_cv/1000:.1f}k" if n_cv >= 1000 else f"n={n_cv}", ha="center", va="bottom", fontsize=6)
        else:
            axes[0].text(i + width/2, 0.01, "N/A", ha="center", va="bottom", fontsize=6)

    # Panel B: mean gain
    dg_gain = [float(df[df["algorithm"] == a]["dg_mean_gain"].iloc[0]) if not df[df["algorithm"] == a].empty else np.nan for a in variants]
    cv_gain = [float(df[df["algorithm"] == a]["cv_mean_gain"].iloc[0]) if not df[df["algorithm"] == a].empty else np.nan for a in variants]
    axes[1].bar(x - width/2, dg_gain, width, label="dual-guided", color="#D55E00")
    axes[1].bar(x + width/2, cv_gain, width, label="conventional", color="#56B4E9")
    axes[1].set_xticks(x)
    axes[1].set_xticklabels(variants)
    axes[1].set_ylabel("Mean gain (%)")
    axes[1].set_title("Gain after repair", fontsize=11, pad=30)
    for i, (n_dg, n_cv, y_dg, y_cv) in enumerate(zip(dg_n, cv_n, dg_gain, cv_gain)):
        if not np.isnan(y_dg):
            axes[1].text(i - width/2, y_dg + 0.038, f"n={n_dg/1000:.1f}k" if n_dg >= 1000 else f"n={n_dg}", ha="center", va="bottom", fontsize=6)
        else:
            axes[1].text(i - width/2, 0.01, "N/A", ha="center", va="bottom", fontsize=6)
        if not np.isnan(y_cv):
            axes[1].text(i + width/2, y_cv + 0.038, f"n={n_cv/1000:.1f}k" if n_cv >= 1000 else f"n={n_cv}", ha="center", va="bottom", fontsize=6)
        else:
            axes[1].text(i + width/2, 0.01, "N/A", ha="center", va="bottom", fontsize=6)

    fig.tight_layout(rect=(0, 0, 1, 0.86))
    save_fig(fig, figures_dir, "fig7_operator_utility")
    _write_caption(
        figures_dir,
        "fig7_operator_utility",
        "Utility of dual-guided operators relative to conventional operators. Left: fraction of adaptation segments that improved the current solution. Right: mean gain after repair. Labels above bars report the number of observed dual-guided and conventional calls used in each estimate. For repair-guided variants, the dual-guided category denotes repair decisions taken while dual information was available."
    )


# ─────────────────────────────────────────────────────────────────────────────
# LaTeX table helpers
# ─────────────────────────────────────────────────────────────────────────────

def _tex_tabular(header: list, rows: list, col_spec: str = None) -> str:
    n = len(header)
    spec = col_spec or ("l" + "r" * (n - 1))
    lines = [f"\\begin{{tabular}}{{{spec}}}", "  \\toprule",
             "  " + " & ".join(str(h) for h in header) + " \\\\", "  \\midrule"]
    for row in rows:
        lines.append("  " + " & ".join(str(c) for c in row) + " \\\\")
    lines += ["  \\bottomrule", "\\end{tabular}"]
    return "\n".join(lines) + "\n"


def _fmt(v, digits=2):
    if isinstance(v, float) and np.isnan(v):
        return "--"
    if isinstance(v, float):
        return f"{v:.{digits}f}"
    try:
        if np.isnan(float(v)):
            return "--"
    except (TypeError, ValueError):
        pass
    return str(v)


def _write_tex(tables_dir: Path, stem: str, content: str):
    tables_dir.mkdir(parents=True, exist_ok=True)
    p = tables_dir / f"{stem}.tex"
    p.write_text(content)
    print(f"  Saved: {p}")


def _write_caption(out_dir: Path, stem: str, content: str):
    out_dir.mkdir(parents=True, exist_ok=True)
    p = out_dir / f"{stem}.caption.txt"
    p.write_text(content.strip() + "\n")
    print(f"  Saved: {p}")


def _size_group(n):
    try:
        n = int(n)
    except (TypeError, ValueError):
        return "unknown"
    if n <= 20:
        return "small"
    if n <= 100:
        return "medium"
    return "large"


def tab1_ablation_mean_rpd(analysis_dir: Path, tables_dir: Path, family: str | None = None):
    df = require_csv(analysis_dir / "ablation_table.csv")
    df = df.rename(columns={"instancia": "instance", "algoritmo": "algorithm"})
    rpd_col = next((c for c in ("mean_rpd", "rpd", "gap_bks_pct") if c in df.columns), None)
    if rpd_col is None:
        print("WARN: no RPD column in ablation_table.csv; skipping tab1")
        return
    df["size_group"] = df["n"].apply(_size_group) if "n" in df.columns else "all"
    family = family or infer_family_from_analysis(analysis_dir)
    algs = family_variants_from_df(df, family)
    groups = [g for g in ("small", "medium", "large") if g in df["size_group"].unique()]
    if not groups:
        groups = ["all"]
    header = ["Variant"] + [f"{g} (mean)" for g in groups] + [f"{g} (med)" for g in groups]
    rows = []
    for alg in algs:
        sub = df[df["algorithm"] == alg]
        row = [alg]
        for g in groups:
            vals = sub[sub["size_group"] == g][rpd_col] if g != "all" else sub[rpd_col]
            row.append(_fmt(vals.mean()))
        for g in groups:
            vals = sub[sub["size_group"] == g][rpd_col] if g != "all" else sub[rpd_col]
            row.append(_fmt(vals.median()))
        rows.append(row)
    _write_tex(tables_dir, "tab1_ablation_mean_rpd", _tex_tabular(header, rows))


def tab2_ablation_wtl(analysis_dir: Path, tables_dir: Path, family: str | None = None):
    df = require_csv(analysis_dir / "ablation_table.csv")
    df = df.rename(columns={"instancia": "instance", "algoritmo": "algorithm"})
    col_map = {}
    for dest, candidates in (("wins", ("wins_vs_A0", "wins")),
                              ("ties",  ("ties_vs_A0",  "ties")),
                              ("losses", ("losses_vs_A0", "losses"))):
        for c in candidates:
            if c in df.columns:
                col_map[dest] = c
                break
    if len(col_map) < 3:
        print("WARN: W/T/L columns not found; skipping tab2")
        return
    family = family or infer_family_from_analysis(analysis_dir)
    baseline = family_spec(family)["baseline"]
    algs = [a for a in family_variants_from_df(df, family) if a != baseline]

    # (a) W/T/L by run (instance-seed)
    header = ["Variant", "N runs", "W runs", "T runs", "L runs"]
    rows = []
    for alg in algs:
        sub = df[df["algorithm"] == alg]
        rows.append([alg,
                     str(int(sub[[col_map["wins"], col_map["ties"], col_map["losses"]]].sum(axis=1).sum())),
                     str(int(sub[col_map["wins"]].sum())),
                     str(int(sub[col_map["ties"]].sum())),
                     str(int(sub[col_map["losses"]].sum()))])
    _write_tex(tables_dir, "tab2a_ablation_wtl_runs", _tex_tabular(header, rows))

    # (b) W/T/L by instance (aligned with Wilcoxon)
    inst_path = analysis_dir / "ablation_wtl_instances.csv"
    if inst_path.exists():
        inst_df = pd.read_csv(inst_path)
        header = ["Variant", "N instances", "W instances", "T instances", "L instances"]
        rows = []
        for alg in algs:
            sub = inst_df[inst_df["algorithm"] == alg]
            if sub.empty:
                continue
            r = sub.iloc[0]
            rows.append([alg,
                         str(int(r["n_instances"])),
                         str(int(r["wins_instances"])),
                         str(int(r["ties_instances"])),
                         str(int(r["losses_instances"])),
                         ])
        _write_tex(tables_dir, "tab2b_ablation_wtl_instances", _tex_tabular(header, rows))
    else:
        print("WARN: ablation_wtl_instances.csv not found; skipping tab2b")


def _tab_stat_tests(analysis_dir: Path, tables_dir: Path, family: str, stem: str):
    df = require_csv(analysis_dir / "statistical_tests.csv")
    sub = df[df["family"] == family]
    if sub.empty:
        print(f"WARN: no rows with family={family}; skipping {stem}")
        return
    header = [
        "Comparison", "N", "Ties", r"Med. $\Delta$ (\%)", r"95\% CI",
        r"$p_\text{adj}$", "r", "Effect"
    ]
    rows = []
    for _, row in sub.iterrows():
        median_delta = row.get("median_delta_pct", float("nan"))
        ci_low = row.get("median_ci_low", float("nan"))
        ci_high = row.get("median_ci_high", float("nan"))
        ci_text = "--"
        if pd.notna(ci_low) and pd.notna(ci_high):
            ci_text = f"[{_fmt(ci_low, 2)}, {_fmt(ci_high, 2)}]"
        n_pairs = row.get("n_pairs", float("nan"))
        effect_text = str(row.get("effect_class", "--"))
        p_adj = row.get("p_adjusted", float("nan"))
        if pd.notna(n_pairs) and int(n_pairs) < 5:
            effect_text = "insufficient nonzero"
        else:
            effect_text = effect_text.replace("insufficient_nonzero", "insufficient nonzero").replace("na", "insufficient nonzero")
            if pd.notna(p_adj) and p_adj > 0.05:
                effect_text = "exploratory"
        rows.append([
            str(row["comparison"]).replace("→", r"$\rightarrow$"),
            str(int(n_pairs)) if pd.notna(n_pairs) else "--",
            str(int(row.get("n_ties", 0))) if pd.notna(row.get("n_ties")) else "--",
            _fmt(median_delta, 2),
            ci_text,
            _fmt(row.get("p_adjusted"), 4),
            _fmt(row.get("effect_r"), 3),
            effect_text,
        ])
    _write_tex(tables_dir, stem, _tex_tabular(header, rows))


def tab3_statistical_tests(analysis_dir: Path, tables_dir: Path):
    _tab_stat_tests(analysis_dir, tables_dir, "vs_A0", "tab3_statistical_tests")


def tab4_incremental_tests(analysis_dir: Path, tables_dir: Path):
    _tab_stat_tests(analysis_dir, tables_dir, "incremental", "tab4_incremental_tests")


def tab5_ttt_summary(analysis_dir: Path, tables_dir: Path, family: str | None = None):
    df = require_csv(analysis_dir / "ttt_table.csv")
    family = family or infer_family_from_analysis(analysis_dir)
    algs = family_variants_from_df(df, family)
    deltas = sorted(df["delta_pct"].unique())
    header = ["Variant", r"$\delta$ (%)", "Total runs", "Succ.", "Cens.",
              "SR@30s", "Mean TTT (succ.)", "Med. TTT (succ.)", "P25", "P75"]
    rows = []
    for alg in algs:
        for d in deltas:
            sub = df[(df["algorithm"] == alg) & (df["delta_pct"] == d)]
            if sub.empty:
                continue
            r = sub.iloc[0]
            rows.append([alg, _fmt(d, 1),
                         str(int(r["total_runs"])) if "total_runs" in r and not pd.isna(r["total_runs"]) else "--",
                         str(int(r["successful_runs"])) if "successful_runs" in r and not pd.isna(r["successful_runs"]) else "--",
                         str(int(r["censored_runs"])) if "censored_runs" in r and not pd.isna(r["censored_runs"]) else "--",
                         _fmt(r.get("success_rate_30s"), 3),
                         _fmt(r.get("mean_ttt_success"), 2),
                         _fmt(r.get("median_ttt_success"), 2),
                         _fmt(r.get("p25_ttt_success"), 2),
                         _fmt(r.get("p75_ttt_success"), 2)])
    _write_tex(tables_dir, "tab5_ttt_summary", _tex_tabular(header, rows))


def tab9_by_size(analysis_dir: Path, tables_dir: Path, family: str | None = None):
    by_size_path = analysis_dir / "ablation_by_size.csv"
    if not by_size_path.exists():
        print("WARN: ablation_by_size.csv not found; skipping tab9")
        return
    df = pd.read_csv(by_size_path)
    size_order = ["small", "medium", "large"]
    family = family or infer_family_from_analysis(analysis_dir)
    baseline = family_spec(family)["baseline"]
    algs = [a for a in family_variants_from_df(df, family) if a != baseline]
    delta_col = "median_delta_vs_baseline" if "median_delta_vs_baseline" in df.columns else "median_delta_vs_A0"
    present_groups = [sg for sg in size_order if sg in set(df["size_group"].unique())]
    include_size_group = len(present_groups) > 1
    header = ["Variant"]
    if include_size_group:
        header.append("Size group")
    header += ["N inst.", "N runs", f"Med. Delta vs {baseline} (pct)", "W runs", "T runs", "L runs"]
    rows = []
    for alg in algs:
        for sg in present_groups:
            sub = df[(df["algorithm"] == alg) & (df["size_group"] == sg)]
            if sub.empty:
                continue
            r = sub.iloc[0]
            n_runs = int(r["wins"] + r["ties"] + r["losses"]) if all(k in r for k in ["wins", "ties", "losses"]) else 0
            row = [alg]
            if include_size_group:
                row.append(sg)
            row += [
                str(int(r["n_instances"])) if "n_instances" in r else "--",
                str(n_runs),
                _fmt(r.get(delta_col), 2),
                str(int(r["wins"])) if "wins" in r else "--",
                str(int(r["ties"])) if "ties" in r else "--",
                str(int(r["losses"])) if "losses" in r else "--",
            ]
            rows.append(row)
    _write_tex(tables_dir, "tab9_by_size", _tex_tabular(header, rows))


def tab6_master_analysis(analysis_dir: Path, tables_dir: Path, family: str | None = None):
    master_analysis_path = analysis_dir / "master_analysis.csv"
    trigger_path = analysis_dir / "master_trigger_summary.csv"
    recomb_path = analysis_dir / "master_recombination_summary.csv"
    snapshot_path = analysis_dir / "master_snapshot_pool_summary.csv"
    family = family or infer_family_from_analysis(analysis_dir)
    if not master_analysis_path.exists() and trigger_path.exists() and recomb_path.exists() and snapshot_path.exists():
        trig = require_csv(trigger_path)
        recomb = require_csv(recomb_path)
        snap = require_csv(snapshot_path)
        algs = family_variants_from_df(trig, family)
        header = [
            "Algorithm", "Periodic calls", "Stagnation calls", r"P(useful|periodic)",
            r"P(useful|stagn.)", "Multi-parent rate", "Selected parents", "Snapshot discard"
        ]
        rows = []
        trig_idx = trig.set_index(["algorithm", "reason"])
        recomb_idx = recomb[recomb["reason"] == "periodic"].set_index("algorithm")
        snap_idx = snap.groupby("algorithm", as_index=False).mean(numeric_only=True).set_index("algorithm")
        for alg in algs:
            if alg not in snap_idx.index and alg not in recomb_idx.index:
                continue
            per_calls = float(trig_idx.loc[(alg, "periodic")]["n_calls"]) if (alg, "periodic") in trig_idx.index else float("nan")
            stag_calls = float(trig_idx.loc[(alg, "stagnation")]["n_calls"]) if (alg, "stagnation") in trig_idx.index else float("nan")
            per_useful = float(trig_idx.loc[(alg, "periodic")]["trigger_useful_immediate"]) if (alg, "periodic") in trig_idx.index else float("nan")
            stag_useful = float(trig_idx.loc[(alg, "stagnation")]["trigger_useful_immediate"]) if (alg, "stagnation") in trig_idx.index else float("nan")
            multi = float(recomb_idx.loc[alg]["selected_multi_parent_route_rate"]) if alg in recomb_idx.index else float("nan")
            parents = float(recomb_idx.loc[alg]["selected_parent_state_count"]) if alg in recomb_idx.index else float("nan")
            discard = float(snap_idx.loc[alg]["snapshot_nominal_pool_discarded_pct"]) if alg in snap_idx.index else float("nan")
            rows.append([
                alg,
                str(int(per_calls)) if not np.isnan(per_calls) else "--",
                str(int(stag_calls)) if not np.isnan(stag_calls) else "--",
                _fmt(per_useful, 3),
                _fmt(stag_useful, 3),
                _fmt(multi, 3),
                _fmt(parents, 1),
                _fmt(discard, 1),
            ])
        _write_tex(tables_dir, "tab6_master_analysis", _tex_tabular(header, rows))
        return

    df = require_csv(master_analysis_path)
    outcomes_path = analysis_dir / "master_outcomes.csv"
    outcomes = require_csv(outcomes_path) if outcomes_path.exists() else pd.DataFrame()
    algs = family_variants_from_df(df, family)
    header = [
        "Algorithm", "Calls", "Mean validated gain (+ better)", "Changed", "Imp. current",
        "Reinserted", "Global best", r"P(GB|reins.)", r"P(GB|imp.)"
    ]
    rows = []
    for alg in algs:
        sub = df[df["algorithm"] == alg]
        if sub.empty:
            continue
        out = outcomes[outcomes["algorithm"] == alg] if not outcomes.empty else pd.DataFrame()
        rows.append([
            alg,
            str(int(sub["n_calls"].sum())) if "n_calls" in sub.columns else "--",
            _fmt(sub["mean_master_gain_validated_pct"].mean() if "mean_master_gain_validated_pct" in sub.columns else float("nan"), 3),
            _fmt(out["changed_rate"].iloc[0] if not out.empty and "changed_rate" in out.columns else float("nan"), 3),
            _fmt(out["improved_current_rate"].iloc[0] if not out.empty and "improved_current_rate" in out.columns else float("nan"), 3),
            _fmt(out["reinserted_rate"].iloc[0] if not out.empty and "reinserted_rate" in out.columns else float("nan"), 3),
            _fmt(out["improved_global_rate"].iloc[0] if not out.empty and "improved_global_rate" in out.columns else float("nan"), 3),
            _fmt(out["p_global_best_given_reinserted"].iloc[0] if not out.empty and "p_global_best_given_reinserted" in out.columns else float("nan"), 3),
            _fmt(out["p_global_best_given_improved_current"].iloc[0] if not out.empty and "p_global_best_given_improved_current" in out.columns else float("nan"), 3),
        ])
    _write_tex(tables_dir, "tab6_master_analysis", _tex_tabular(header, rows))


def tab7_time_decomposition(analysis_dir: Path, tables_dir: Path, family: str | None = None):
    df = require_csv(analysis_dir / "time_decomposition_summary.csv")
    family = family or infer_family_from_analysis(analysis_dir)
    algs = family_variants_from_df(df, family)
    validation_series = pd.to_numeric(df.get("time_validation_pct", 0.0), errors="coerce").fillna(0.0)
    include_validation = float(validation_series.abs().max()) >= 0.05
    header = ["Algorithm", "Search", "Pool", "Master"]
    if include_validation:
        header.append("Validation")
    header.append("Closure err.")
    rows = []
    for alg in algs:
        sub = df[df["algorithm"] == alg]
        if sub.empty:
            continue
        r = sub.iloc[0]
        search = sum(float(r.get(c, 0.0)) for c in [
            "time_destroy_pct", "time_repair_pct", "time_local_search_pct", "time_acceptance_pct"
        ])
        pool = sum(float(r.get(c, 0.0)) for c in [
            "time_pool_insert_pct", "time_pool_prune_pct", "time_dual_scoring_pct"
        ])
        master = sum(float(r.get(c, 0.0)) for c in [
            "time_master_build_pct", "time_master_lp_pct", "time_master_mip_pct", "time_master_decode_pct"
        ])
        validation = float(r.get("time_validation_pct", 0.0))
        closure = float(r.get("closure_error_pct", 0.0))
        row = [alg, _fmt(search, 1), _fmt(pool, 1), _fmt(master, 1)]
        if include_validation:
            row.append(_fmt(validation, 1))
        row.append(_fmt(closure, 1))
        rows.append(row)
    _write_tex(tables_dir, "tab7_time_decomposition", _tex_tabular(header, rows))


def tab8_bks_comparison(analysis_dir: Path, tables_dir: Path, family: str | None = None):
    df = require_csv(analysis_dir / "ablation_table.csv")
    df = df.rename(columns={"instancia": "instance", "algoritmo": "algorithm"})
    summary_path = analysis_dir.parent / "summary.csv"
    summary_df = require_csv(summary_path) if summary_path.exists() else pd.DataFrame()
    if not summary_df.empty:
        summary_df = summary_df.rename(columns={"instancia": "instance", "algoritmo": "algorithm"})
    rpd_col = next((c for c in ("mean_rpd", "rpd", "gap_bks_pct") if c in df.columns), None)
    family = family or infer_family_from_analysis(analysis_dir)
    highlights = family_highlights_from_df(df, family)
    compare = [a for a in highlights if a in df["algorithm"].unique()]
    if not compare:
        compare = [df["algorithm"].unique()[-1]]
    instances = sorted(df["instance"].unique())
    header = ["Instance", "BKS"] + compare
    rows = []
    for inst in instances:
        sub = df[df["instance"] == inst]
        bks_val = float("nan")
        if "bks" in sub.columns and not sub["bks"].dropna().empty:
            bks_val = sub["bks"].dropna().iloc[0]
        elif not summary_df.empty:
            for col in ("bks", "BKS"):
                if col in summary_df.columns:
                    bsub = summary_df[summary_df["instance"] == inst][col].dropna()
                    if not bsub.empty:
                        bks_val = float(bsub.iloc[0])
                        break
        row = [inst, _fmt(bks_val, 2)]
        for alg in compare:
            asub = sub[sub["algorithm"] == alg]
            if asub.empty:
                row.append("--")
            else:
                rpd_val = float(asub[rpd_col].min()) if rpd_col else float("nan")
                row.append(f"{_fmt(rpd_val, 2)}\\%")
        rows.append(row)
    _write_tex(tables_dir, "tab8_bks_comparison", _tex_tabular(header, rows))


# ─────────────────────────────────────────────────────────────────────────────
# Dispatcher
# ─────────────────────────────────────────────────────────────────────────────

def run_all_figures(analysis_dir: Path, figures_dir: Path, family: str):
    for fn in (fig1_ablation_bar, fig1_ablation_bar_runs, fig2_convergence, fig3_ttt_ecdf,
               fig4_master_contribution, fig5_time_decomposition,
               fig6_dual_evolution, fig7_operator_utility):
        try:
            fn(analysis_dir, figures_dir, family)
        except FileNotFoundError as exc:
            print(f"SKIP {fn.__name__}: {exc}")


def run_all_tables(analysis_dir: Path, tables_dir: Path, family: str):
    table_fns = (
        lambda a, t: tab1_ablation_mean_rpd(a, t, family),
        lambda a, t: tab2_ablation_wtl(a, t, family),
        tab3_statistical_tests,
        tab4_incremental_tests,
        lambda a, t: tab5_ttt_summary(a, t, family),
        lambda a, t: tab6_master_analysis(a, t, family),
        lambda a, t: tab7_time_decomposition(a, t, family),
        lambda a, t: tab8_bks_comparison(a, t, family),
        lambda a, t: tab9_by_size(a, t, family),
    )
    for fn in table_fns:
        try:
            fn(analysis_dir, tables_dir)
        except FileNotFoundError as exc:
            name = getattr(fn, "__name__", str(fn))
            print(f"SKIP {name}: {exc}")


def main_paper(args):
    analysis_dir = Path(args.analysis_dir)
    run_dir = Path("results") / args.run_id if args.run_id else Path(".")
    figures_dir = run_dir / "figures"
    tables_dir = run_dir / "tables"
    family = args.family or infer_family_from_analysis(analysis_dir)
    print(f"Using plot family: {family}")
    sub = args.subcommand
    dispatch = {
        "ablation":    lambda: fig1_ablation_bar(analysis_dir, figures_dir, family),
        "convergence": lambda: fig2_convergence(analysis_dir, figures_dir, family),
        "ttt":         lambda: fig3_ttt_ecdf(analysis_dir, figures_dir, family),
        "master":      lambda: fig4_master_contribution(analysis_dir, figures_dir, family),
        "time":        lambda: fig5_time_decomposition(analysis_dir, figures_dir, family),
        "duals":       lambda: fig6_dual_evolution(analysis_dir, figures_dir, family),
        "utility":     lambda: fig7_operator_utility(analysis_dir, figures_dir, family),
        "tables":      lambda: run_all_tables(analysis_dir, tables_dir, family),
        "all":         lambda: (run_all_figures(analysis_dir, figures_dir, family),
                                 run_all_tables(analysis_dir, tables_dir, family)),
    }
    if sub not in dispatch:
        print(f"Unknown subcommand: {sub}. Choose from: {', '.join(dispatch)}")
        return
    dispatch[sub]()


def parse_args():
    parser = argparse.ArgumentParser(
        description="Plot results — legacy mode (--dir) or paper mode (subcommand --run-id)"
    )
    parser.add_argument(
        "subcommand", nargs="?",
        choices=["ablation", "convergence", "ttt", "master", "time", "duals", "utility", "tables", "all"],
        help="Paper figure/table subcommand",
    )
    parser.add_argument("--run-id", default=None, help="Run ID for paper mode output paths")
    parser.add_argument("--analysis-dir", default="analysis", help="Analysis CSV directory")
    parser.add_argument("--family", default=None, help="Analysis family preset for paper mode")
    parser.add_argument("--dir", default=".", help="(Legacy) run directory with summary.csv")
    parser.add_argument("--out", default=None, help="(Legacy) output base directory")
    return parser.parse_args()


def main():
    args = parse_args()
    if args.subcommand is not None:
        main_paper(args)
    else:
        main_legacy()


if __name__ == "__main__":
    main()
