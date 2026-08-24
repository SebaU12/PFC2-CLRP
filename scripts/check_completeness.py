#!/usr/bin/env python3
"""Check completeness of a benchmark campaign summary.csv."""
import argparse
import sys
from pathlib import Path

import pandas as pd

ANALYSIS_FAMILIES = {
    "legacy_ablation": ["A0", "A1", "A2", "A2R", "A3C", "A3D", "A3CD"],
    "main_ablation": ["A0", "A1", "A2", "A2R", "A3C", "A3D-e100", "A3X-RC", "A2-DR-03"],
    "eta_sweep": ["A3D-dec", "A3D-e25", "A3D-e50", "A3D-e75", "A3D-e100"],
    "dual_repair": ["A2", "A2-DR-01", "A2-DR-03", "A2-DR-05", "A2-DR-07"],
    "reduced_cost_destroy": ["A2", "A3C", "A3X-RC", "A3X-RC2"],
    "depot_dual": ["A2", "A3D", "A3D*", "A3D-dec", "A3D-e75", "A3D-e100"],
}
EXPECTED_VARIANTS = ANALYSIS_FAMILIES["legacy_ablation"]
EXPECTED_SEEDS = [11, 23, 37]


def infer_family(df: pd.DataFrame) -> str:
    present = set(df["algoritmo"].astype(str).unique())
    scored = []
    for name, variants in ANALYSIS_FAMILIES.items():
        overlap = len(present & set(variants))
        if overlap > 0:
            scored.append((overlap, len(variants), name))
    if not scored:
        return "legacy_ablation"
    scored.sort(key=lambda item: (item[0], -item[1]), reverse=True)
    return scored[0][2]


def main():
    parser = argparse.ArgumentParser(description="Check benchmark campaign completeness")
    parser.add_argument("summary_csv", help="Path to summary.csv")
    parser.add_argument(
        "--variants",
        nargs="+",
        default=EXPECTED_VARIANTS,
        help="Expected algorithm variants",
    )
    parser.add_argument(
        "--family",
        default=None,
        help="Analysis family preset. If omitted, inferred from summary.csv",
    )
    parser.add_argument(
        "--seeds",
        nargs="+",
        type=int,
        default=EXPECTED_SEEDS,
        help="Expected seeds",
    )
    args = parser.parse_args()

    path = Path(args.summary_csv)
    if not path.exists():
        print(f"ERROR: {path} not found", file=sys.stderr)
        sys.exit(1)

    df = pd.read_csv(path)

    required_cols = {"instancia", "algoritmo", "seed"}
    missing = required_cols - set(df.columns)
    if missing:
        print(f"ERROR: Missing columns: {missing}", file=sys.stderr)
        sys.exit(1)

    instances = sorted(df["instancia"].unique())
    if args.family:
        if args.family not in ANALYSIS_FAMILIES:
            valid = ", ".join(sorted(ANALYSIS_FAMILIES.keys()))
            print(f"ERROR: unknown family '{args.family}'. Valid values: {valid}", file=sys.stderr)
            sys.exit(1)
        variants = ANALYSIS_FAMILIES[args.family]
        family = args.family
    elif args.variants != EXPECTED_VARIANTS:
        variants = args.variants
        family = "custom"
    else:
        family = infer_family(df)
        variants = ANALYSIS_FAMILIES[family]
    seeds = args.seeds

    total_expected = len(instances) * len(variants) * len(seeds)
    missing_cells = []

    for inst in instances:
        for alg in variants:
            for seed in seeds:
                mask = (df["instancia"] == inst) & (df["algoritmo"] == alg) & (df["seed"] == seed)
                if mask.sum() == 0:
                    missing_cells.append((inst, alg, seed))
                elif mask.sum() > 1:
                    print(f"WARN: duplicate row for ({inst}, {alg}, {seed})")

    print(f"Instances:         {len(instances)}")
    print(f"Family:            {family}")
    print(f"Variants:          {len(variants)} {variants}")
    print(f"Seeds:             {len(seeds)}")
    print(f"Expected rows:     {total_expected}")
    print(f"Actual rows:       {len(df)}")
    print(f"Missing cells:     {len(missing_cells)}")

    if missing_cells:
        print("\nMissing (instance, algorithm, seed):")
        for cell in missing_cells[:50]:
            print(f"  {cell[0]}, {cell[1]}, seed={cell[2]}")
        if len(missing_cells) > 50:
            print(f"  ... and {len(missing_cells) - 50} more")
        sys.exit(1)
    else:
        print("\nAll cells present. Campaign complete.")


if __name__ == "__main__":
    main()
