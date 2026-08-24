// =============================================================================
// solver.cpp — Implementación de AlgoritmALNS
// =============================================================================
//
// Esta implementación es intencionalmente mínima. Todo el trabajo real está
// en alns.cpp (el motor). AlgoritmALNS solo:
//   1. Guarda la configuración y los operadores al construirse.
//   2. Delega la ejecución a ejecutar_alns() cuando se llama ejecutar().
//
// Este patrón de "envolver" la función libre en una clase que implementa
// IAlgoritmo es lo que permite usar ALNS y MA|PM indistintamente.
//
// =============================================================================
#include "solver.h"

// Guardar configuración y operadores por movimiento (sin copias innecesarias)
AlgoritmALNS::AlgoritmALNS(ConfigALNS cfg, std::vector<OperadorFn> destroyers,
                            std::vector<OperadorFn> repairers)
    : cfg_(std::move(cfg)), destroyers_(std::move(destroyers)),
      repairers_(std::move(repairers)) {}

// Delegar completamente al motor genérico. No hay lógica adicional aquí.
ResultadoAlgoritmo AlgoritmALNS::ejecutar(const EstadoLRP &sol_inicial) {
  last_run_stats_ = {};
  ALNSCallbacks callbacks;
  callbacks.on_destroy_time = [&](double sec) { last_run_stats_.time_destroy += sec; };
  callbacks.on_repair_time = [&](double sec) { last_run_stats_.time_repair += sec; };
  callbacks.on_acceptance_time = [&](double sec) { last_run_stats_.time_acceptance += sec; };
  return ejecutar_alns(sol_inicial, destroyers_, repairers_, cfg_, &callbacks);
}

EstadisticasAlgoritmo AlgoritmALNS::estadisticas() const {
  EstadisticasAlgoritmo out;
  out.metricas["time_destroy"] = last_run_stats_.time_destroy;
  out.metricas["time_repair"] = last_run_stats_.time_repair;
  out.metricas["time_local_search"] = last_run_stats_.time_local_search;
  out.metricas["time_acceptance"] = last_run_stats_.time_acceptance;
  out.metricas["time_pool_insert"] = last_run_stats_.time_pool_insert;
  out.metricas["time_pool_prune"] = last_run_stats_.time_pool_prune;
  out.metricas["time_dual_scoring"] = last_run_stats_.time_dual_scoring;
  out.metricas["time_master_build"] = last_run_stats_.time_master_build;
  out.metricas["time_master_lp"] = last_run_stats_.time_master_lp;
  out.metricas["time_master_mip"] = last_run_stats_.time_master_mip;
  out.metricas["time_master_decode"] = last_run_stats_.time_master_decode;
  out.metricas["time_validation"] = last_run_stats_.time_validation;
  return out;
}
