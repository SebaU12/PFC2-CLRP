#!/usr/bin/env bash
# run_pilot_shadow.sh — ejecuta el pilot batch de shadow gate logging (32 runs)
# Uso: bash scripts/run_pilot_shadow.sh [--dry-run]
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BINARY="$REPO_ROOT/build/run_benchmark"
INSTANCES="$REPO_ROOT/data/instances/pilot"
BKS="$REPO_ROOT/data/reference/bks.csv"
PROFILE="pilot_shadow"
MODE="pilot_shadow"

if [[ ! -f "$BINARY" ]]; then
  echo "ERROR: binario no encontrado: $BINARY"
  echo "Ejecuta: cmake --build build --target run_benchmark"
  exit 1
fi

if [[ "${1:-}" == "--dry-run" ]]; then
  echo "[DRY-RUN] Comando:"
  echo "  $BINARY $INSTANCES $BKS $MODE --profile $PROFILE"
  echo ""
  echo "Instancias ($(ls "$INSTANCES"/*.dat 2>/dev/null | wc -l)):"
  ls "$INSTANCES"/*.dat 2>/dev/null | xargs -I{} basename {}
  exit 0
fi

echo "=== Pilot batch: shadow gate logging ==="
echo "Instancias: $INSTANCES"
echo "Perfil:     $PROFILE  (seeds=101,307, time_limit=30s)"
echo "Modo:       $MODE  (A3C-pilot + A3D-e100-pilot)"
echo "Runs:       2 variantes x $(ls "$INSTANCES"/*.dat | wc -l) instancias x 2 seeds = 32"
echo ""

"$BINARY" "$INSTANCES" "$BKS" "$MODE" --profile "$PROFILE"
