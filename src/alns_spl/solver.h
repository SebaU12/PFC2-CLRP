#pragma once

#include "../alns/alns.h"
#include "../algoritmo.h"
#include "master.h"
#include "pool.h"

#include <vector>

namespace alns_spl {

enum class VarianteALNSSPL {
  A0,
  A1,
  A2,
  A3,
};

struct ConfigALNSSPL {
  ConfigALNS config_alns;
  MasterConfig config_master;
  VarianteALNSSPL variante = VarianteALNSSPL::A1;
  bool use_master_final = true;
  bool use_master_iterative = false;
  bool use_reinjection = false;
  bool use_reheat = false;
  bool use_dual_customer = false;
  bool use_dual_depot = false;
  bool use_dual_composite = false;
  bool use_reduced_cost_removal = false;
  bool use_reduced_cost_removal_weighted = false;
  bool use_dual_repair = false;
  bool use_conditional_dual_depot_activation = false;
  bool force_gate_open = false;
  bool use_reduced_cost_pruning = false;
  int master_periodo_iter = 0;
  int master_estancamiento_iter = 0;
  bool log_iteration_events = false;
  double reheat_factor = 0.25;
  int reheat_evaluation_window = 100;
  double final_master_time_limit_multiplier = 3.0;
  double dual_smoothing_beta = 0.5;
  double depot_dual_eta = 5.0;
  int depot_dual_activation_stagnation = 0;
  double depot_dual_min_signal_abs = 1e-6;
  double depot_dual_min_nonzero_pct = 25.0;
  double composite_alpha = 0.5;
  double composite_beta = 0.3;
  double composite_gamma = 0.2;
  double dual_repair_alpha = 0.7;
  double dual_repair_beta = 0.3;
  double dual_repair_lambda = 0.3;
  std::size_t pool_max_columnas = 0;
  double pool_prune_fraction = 0.20;
  bool require_lp_duals = false;
};

struct ALNSSPLRunStats {
  int master_iterative_calls = 0;
  int master_calls_by_period = 0;
  int master_calls_by_stagnation = 0;
  int master_final_calls = 0;
  int master_produced_valid_solution = 0;
  int master_improved_current = 0;
  int master_improved_global = 0;
  int reinjections_applied = 0;
  int reheats_applied = 0;
  int dual_lp_calls_attempted = 0;
  int dual_lp_calls_succeeded = 0;
  int dual_lp_calls_missing_backend = 0;
  bool final_master_invocado = false;
  double final_master_time_limit_seg = 0.0;
  bool duales_disponibles = false;
  int dual_guided_fallback_calls = 0;
  int dual_guided_active_calls = 0;
  int dual_guided_operator_usos = 0;
  double random_removal_weight = 0.0;
  double worst_removal_weight = 0.0;
  double shaw_removal_weight = 0.0;
  double route_removal_weight = 0.0;
  double depot_closing_weight = 0.0;
  double dual_guided_operator_weight = 0.0;
  int dual_depot_fallback_calls = 0;
  int dual_depot_active_calls = 0;
  int dual_depot_operator_usos = 0;
  int dual_depot_gated_skips = 0;
  int dual_depot_signal_skips = 0;
  double dual_depot_operator_weight = 0.0;
  double dual_depot_signal_sum = 0.0;
  int composite_fallback_calls = 0;
  int composite_active_calls = 0;
  int composite_operator_usos = 0;
  int composite_improving_calls = 0;
  double composite_gain_sum = 0.0;
  double composite_operator_weight = 0.0;
  int reduced_cost_fallback_calls = 0;
  int reduced_cost_active_calls = 0;
  int reduced_cost_operator_usos = 0;
  int reduced_cost_improving_calls = 0;
  double reduced_cost_gain_sum = 0.0;
  double reduced_cost_operator_weight = 0.0;
  int dual_repair_bonus_active = 0;
  int dual_repair_insertions = 0;
  int dual_repair_decision_inversions = 0;
  int dual_repair_negative_rc_routes = 0;
  int dual_repair_new_routes = 0;
  int pool_prunings = 0;
  int pool_columns_removed = 0;
  bool pool_used_dual_pruning = false;
  double total_master_lp_time_sec = 0.0;
  double total_master_mip_time_sec = 0.0;
  double time_destroy = 0.0;
  double time_repair = 0.0;
  double time_local_search = 0.0;
  double time_acceptance = 0.0;
  double time_pool_insert = 0.0;
  double time_pool_prune = 0.0;
  double time_dual_scoring = 0.0;
  double time_master_build = 0.0;
  double time_master_incremental = 0.0;
  double time_master_model_io = 0.0;
  double time_master_parse = 0.0;
  double time_master_decode = 0.0;
  double time_validation = 0.0;
  double time_master_guidance_update = 0.0;
  double time_master_objective = 0.0;
  double time_state_copy = 0.0;
  double time_event_logging = 0.0;
  double last_active_column_rate = 0.0;
  int num_reheats = 0;
  int reheats_without_improvement = 0;
  double reheat_effect_mean_pct = 0.0;
  std::string best_solution_origin = "initial";
};

class AlgoritmALNSSPL : public IAlgoritmo {
public:
  AlgoritmALNSSPL(ConfigALNSSPL cfg, std::vector<OperadorFn> destroyers,
                  std::vector<OperadorFn> repairers);

  ResultadoAlgoritmo ejecutar(const EstadoLRP &sol_inicial) override;
  std::string nombre() const override;
  EstadisticasAlgoritmo estadisticas() const override;
  const ALNSSPLRunStats &ultima_ejecucion_stats() const { return last_run_stats_; }

private:
  ConfigALNSSPL cfg_;
  std::vector<OperadorFn> destroyers_;
  std::vector<OperadorFn> repairers_;
  ALNSSPLRunStats last_run_stats_;
};

} // namespace alns_spl
