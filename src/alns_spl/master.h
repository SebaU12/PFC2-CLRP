#pragma once

#include "../estado.h"
#include "pool.h"

#include <cstddef>
#include <string>
#include <vector>

namespace alns_spl {

enum class MasterBackendKind {
  Auto,
  InternalExact,
  HighsCli,
};

struct MasterConfig {
  MasterBackendKind backend = MasterBackendKind::Auto;
  std::size_t max_columnas_snapshot = 48;
  std::size_t max_nodos_busqueda = 200000;
  double highs_time_limit_seg = 5.0;
  int highs_random_seed = 42;
  int highs_threads = 1;
  std::string highs_executable_override;
};

struct MasterSolveResult {
  bool solved = false;
  bool snapshot_feasible = false;
  bool decoded_valid = false;
  bool normalized = false;
  bool lp_duals_valid = false;
  bool used_fallback = false;
  bool used_warm_start = false;
  bool used_incremental_snapshot = false;
  std::string backend_name;
  std::string mensaje;
   std::string lp_status;
   std::string mip_status;
   std::string termination_reason;
  std::vector<std::size_t> selected_indices;
  std::vector<double> customer_duals;
  std::vector<double> depot_duals;
  std::vector<double> act_duals;
  std::vector<double> lp_column_values;
  std::vector<double> lp_depot_open_values;
  std::vector<double> exact_route_reduced_costs;
  std::vector<double> depot_capacity_slacks;
  std::size_t reused_columns = 0;
  std::size_t added_columns = 0;
  double lp_solve_time_sec = 0.0;
  double mip_solve_time_sec = 0.0;
  double build_time_sec = 0.0;
  double incremental_time_sec = 0.0;
  double lp_model_write_time_sec = 0.0;
  double lp_parse_time_sec = 0.0;
  double mip_model_write_time_sec = 0.0;
  double mip_warm_start_write_time_sec = 0.0;
  double mip_parse_time_sec = 0.0;
  double decode_time_sec = 0.0;
  double validation_time_sec = 0.0;
  double lp_objective = 0.0;
  double mip_objective = 0.0;
  double mip_bound = 0.0;
  double mip_gap = 0.0;
  int lp_simplex_iterations = -1;
  int mip_lp_iterations = -1;
  EstadoLRP estado_decodificado;
  double costo_snapshot = 0.0;
  int num_columns = 0;
  int num_active_columns = 0;
  int num_open_depots = 0;
  double dual_customer_mean = 0.0;
  double dual_customer_max = 0.0;
  double dual_customer_std = 0.0;
  double dual_customer_min = 0.0;
  double dual_customer_l1 = 0.0;
  double dual_customer_l2 = 0.0;
  double dual_customer_nonzero_pct = 0.0;
  double dual_customer_entropy = 0.0;
  double dual_customer_top10_mass = 0.0;
  double dual_customer_top20_mass = 0.0;
  double dual_depot_mean = 0.0;
  double dual_depot_max = 0.0;
  double dual_depot_std = 0.0;
  double dual_depot_min = 0.0;
  double dual_depot_l1 = 0.0;
  double dual_depot_l2 = 0.0;
  double dual_depot_nonzero_pct = 0.0;
  double dual_depot_entropy = 0.0;
  double dual_depot_top1_mass = 0.0;
  double dual_depot_top2_mass = 0.0;
  int num_positive_duals = 0;
  bool lp_optimal = false;
  std::string master_call_reason;
  // Stability vs previous call (filled in solver.cpp)
  double dual_customer_spearman_prev = 0.0;
  double dual_customer_cosine_prev = 0.0;
  double dual_customer_top10_jaccard_prev = 0.0;
  double dual_customer_top20_jaccard_prev = 0.0;
  double dual_depot_spearman_prev = 0.0;
  double dual_depot_cosine_prev = 0.0;

  MasterSolveResult(const Matriz &mat, const InstanciaLRP &inst)
      : estado_decodificado(Rutas{}, {}, {}, mat, inst) {}
};

struct MasterSnapshot {
  std::vector<RouteColumn> columnas;
  std::vector<std::size_t> indices_originales;
};

MasterSnapshot construir_snapshot_master(const RoutePool &pool,
                                         const EstadoLRP &estado_protegido,
                                         const MasterConfig &cfg);

MasterSolveResult resolver_master_postproceso(const MasterSnapshot &snapshot,
                                              const Matriz &mat,
                                              const InstanciaLRP &inst,
                                              const MasterConfig &cfg);

MasterSolveResult decodificar_seleccion_master(const std::vector<RouteColumn> &columnas,
                                               const std::vector<std::size_t> &selected_indices,
                                               const Matriz &mat,
                                               const InstanciaLRP &inst);

bool normalizar_estado_master(EstadoLRP &estado);

} // namespace alns_spl
