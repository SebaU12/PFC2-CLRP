#!/usr/bin/env bash
set -euo pipefail

usage() {
  cat <<'EOF'
Usage:
  scripts/run_analysis_pipeline.sh <RUN_ID>
  scripts/run_analysis_pipeline.sh --latest
  scripts/run_analysis_pipeline.sh <RUN_ID> --family <name>
  scripts/run_analysis_pipeline.sh --latest --family <name>

Examples:
  scripts/run_analysis_pipeline.sh 20260727-020922_benchmark_ablation
  scripts/run_analysis_pipeline.sh --latest
  scripts/run_analysis_pipeline.sh 20260729-092514_benchmark_a2_dr_compare --family dual_repair

Notes:
  - If summary.csv or events.csv are missing but runs/*.json are present, the script
    rebuilds the CSV artifacts automatically before analysis.
  - Review-oriented master diagnostics now come from scripts/analyze_master_calls.py
    (triggers, snapshot/pool, recombination, dual/slack). The legacy CSV-based
    master analysis is kept as a best-effort step.
EOF
}

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT_DIR"

RUN_ID=""
FAMILY=""

while [[ $# -gt 0 ]]; do
  case "$1" in
    --latest)
      RUN_ID="__LATEST__"
      shift
      ;;
    --family)
      if [[ $# -lt 2 ]]; then
        echo "ERROR: --family requires a value" >&2
        usage
        exit 1
      fi
      FAMILY="$2"
      shift 2
      ;;
    -h|--help)
      usage
      exit 0
      ;;
    *)
      if [[ -n "$RUN_ID" ]]; then
        echo "ERROR: multiple RUN_ID values provided" >&2
        usage
        exit 1
      fi
      RUN_ID="$1"
      shift
      ;;
  esac
done

if [[ -z "$RUN_ID" ]]; then
  usage
  exit 1
fi

if [[ "$RUN_ID" == "__LATEST__" ]]; then
  RUN_ID="$(ls -td results/20*/ 2>/dev/null | head -1 | xargs basename)"
  if [[ -z "$RUN_ID" ]]; then
    echo "ERROR: no run directories found under results/" >&2
    exit 1
  fi
fi

RUN_DIR="results/$RUN_ID"
ANALYSIS_DIR="$RUN_DIR/analysis"

if [[ ! -d "$RUN_DIR" ]]; then
  echo "ERROR: run directory not found: $RUN_DIR" >&2
  exit 1
fi

mkdir -p "$ANALYSIS_DIR"

if [[ ! -f "$RUN_DIR/summary.csv" || ! -f "$RUN_DIR/events.csv" ]]; then
  echo "==> summary.csv/events.csv missing; rebuilding from runs/*.json"
  python3 scripts/rebuild_run_csvs.py "$RUN_DIR"
fi

echo "==> Using RUN_ID: $RUN_ID"
echo "==> Analysis dir: $ANALYSIS_DIR"
if [[ -n "$FAMILY" ]]; then
  echo "==> Analysis family: $FAMILY"
fi

FAMILY_ARGS=()
if [[ -n "$FAMILY" ]]; then
  FAMILY_ARGS=(--family "$FAMILY")
fi

echo "==> Checking completeness"
python3 scripts/check_completeness.py "$RUN_DIR/summary.csv" "${FAMILY_ARGS[@]}"

echo "==> Running ablation analysis"
python3 scripts/analyze_ablation.py --run-id "$RUN_ID" --out-dir "$ANALYSIS_DIR" "${FAMILY_ARGS[@]}"

echo "==> Running time decomposition analysis"
python3 scripts/analyze_time.py --summary "$RUN_DIR/summary.csv" --out-dir "$ANALYSIS_DIR"

echo "==> Running master-calls JSON analysis"
python3 scripts/analyze_master_calls.py --dir "$RUN_DIR" "${FAMILY_ARGS[@]}"

echo "==> Running anytime/TTT analysis"
python3 scripts/analyze_anytime.py --events "$RUN_DIR/events.csv" --out-dir "$ANALYSIS_DIR" --summary "$RUN_DIR/summary.csv"

echo "==> Running statistical tests"
python3 scripts/statistical_tests.py --deltas "$ANALYSIS_DIR/ablation_deltas.csv" --out-dir "$ANALYSIS_DIR" "${FAMILY_ARGS[@]}"

echo "==> Running legacy CSV-based master analysis (best effort)"
python3 scripts/analyze_master.py --events "$RUN_DIR/events.csv" --out-dir "$ANALYSIS_DIR" "${FAMILY_ARGS[@]}"

echo "==> Running dual structure analysis"
python3 scripts/analyze_dual_structure.py --dir "$RUN_DIR" "${FAMILY_ARGS[@]}"

echo "==> Running operator utility analysis"
python3 scripts/analyze_operator_dual_utility.py --dir "$RUN_DIR" "${FAMILY_ARGS[@]}"

echo "==> Generating all figures and tables"
python3 scripts/plot_results.py all --run-id "$RUN_ID" --analysis-dir "$ANALYSIS_DIR" "${FAMILY_ARGS[@]}"

echo
echo "Pipeline complete. Outputs available in:"
echo "  $ANALYSIS_DIR"
echo "  $RUN_DIR/figures"
echo "  $RUN_DIR/tables"
