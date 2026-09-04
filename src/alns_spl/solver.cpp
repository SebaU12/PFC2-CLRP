#include "solver.h"

#include "../solucion_inicial.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <optional>
#include <numeric>
#include <set>
#include <stdexcept>
#include <string>
#include <unordered_map>

namespace alns_spl {

namespace {

std::string sufijo_variante(VarianteALNSSPL variante) {
  switch (variante) {
  case VarianteALNSSPL::A0:
    return "A0";
  case VarianteALNSSPL::A1:
    return "A1";
  case VarianteALNSSPL::A2:
    return "A2";
  case VarianteALNSSPL::A3:
    return "A3";
  }
  return "A?";
}

bool usa_master_final(const ConfigALNSSPL &cfg) {
  return cfg.use_master_final;
}

bool usa_master_durante_busqueda(const ConfigALNSSPL &cfg) {
  return cfg.use_master_iterative;
}

bool requiere_duales_lp(const ConfigALNSSPL &cfg) {
  return cfg.use_dual_customer || cfg.use_dual_depot || cfg.use_dual_composite ||
         cfg.use_dual_repair || cfg.use_reduced_cost_removal ||
         cfg.use_reduced_cost_removal_weighted || cfg.use_reduced_cost_pruning;
}

void validar_invariantes_run(const ConfigALNSSPL &cfg, const ALNSSPLRunStats &stats) {
  if (!cfg.use_master_iterative && stats.master_iterative_calls != 0) {
    throw std::runtime_error("Invariante violada: master iterativo deshabilitado con llamadas durante la busqueda");
  }
  if (!cfg.use_reinjection && stats.reinjections_applied != 0) {
    throw std::runtime_error("Invariante violada: reinjections_applied debe ser 0 cuando reinjection=false");
  }
  if (!cfg.use_reheat && stats.reheats_applied != 0) {
    throw std::runtime_error("Invariante violada: reheats_applied debe ser 0 cuando reheat=false");
  }
  if (stats.reheats_applied > stats.reinjections_applied) {
    throw std::runtime_error("Invariante violada: reheats_applied no puede exceder reinjections_applied");
  }
  if (cfg.variante == VarianteALNSSPL::A0 &&
      (stats.master_iterative_calls != 0 || stats.master_final_calls != 0)) {
    throw std::runtime_error("Invariante violada: A0 no debe invocar el master");
  }
  if (requiere_duales_lp(cfg) && stats.dual_lp_calls_attempted == 0) {
    throw std::runtime_error("Invariante violada: variante dual sin intentos LP");
  }
  if (requiere_duales_lp(cfg) && stats.dual_lp_calls_succeeded == 0) {
    throw std::runtime_error("Invariante violada: variante dual sin duales LP validos");
  }
}

bool usa_dual_guided_customer(const ConfigALNSSPL &cfg) {
  return cfg.use_dual_customer;
}

bool usa_dual_guided_depot(const ConfigALNSSPL &cfg) {
  return cfg.use_dual_depot;
}

bool usa_dual_guided_composite(const ConfigALNSSPL &cfg) {
  return cfg.use_dual_composite;
}

bool usa_reduced_cost_guided_removal(const ConfigALNSSPL &cfg) {
  return cfg.use_reduced_cost_removal;
}

bool usa_reduced_cost_guided_removal_weighted(const ConfigALNSSPL &cfg) {
  return cfg.use_reduced_cost_removal_weighted;
}

bool usa_dual_guided_repair(const ConfigALNSSPL &cfg) {
  return cfg.use_dual_repair;
}

ConfigALNSSPL with_legacy_variant_flags(ConfigALNSSPL cfg) {
  const bool no_flags = !cfg.use_master_final && !cfg.use_master_iterative && !cfg.use_reinjection &&
                        !cfg.use_reheat && !cfg.use_dual_customer && !cfg.use_dual_depot &&
                        !cfg.use_dual_composite && !cfg.use_reduced_cost_removal &&
                        !cfg.use_reduced_cost_removal_weighted && !cfg.use_dual_repair &&
                        !cfg.use_reduced_cost_pruning;
  if (!no_flags) {
    return cfg;
  }
  switch (cfg.variante) {
  case VarianteALNSSPL::A0:
    break;
  case VarianteALNSSPL::A1:
    cfg.use_master_final = true;
    cfg.use_master_iterative = true;
    break;
  case VarianteALNSSPL::A2:
    cfg.use_master_final = true;
    cfg.use_master_iterative = true;
    cfg.use_reinjection = true;
    break;
  case VarianteALNSSPL::A3:
    cfg.use_master_final = true;
    cfg.use_master_iterative = true;
    cfg.use_reinjection = true;
    cfg.use_reheat = true;
    cfg.use_dual_customer = true;
    cfg.use_dual_depot = true;
    cfg.use_reduced_cost_pruning = true;
    break;
  }
  return cfg;
}

ConfigALNSSPL with_variant_runtime_defaults(ConfigALNSSPL cfg) {
  const bool has_a3_specific_flags = cfg.use_dual_customer || cfg.use_dual_depot ||
                                      cfg.use_dual_composite || cfg.use_dual_repair ||
                                      cfg.use_reduced_cost_removal ||
                                      cfg.use_reduced_cost_removal_weighted ||
                                     cfg.use_reduced_cost_pruning;
  const bool any_explicit_master_flags =
      cfg.use_master_iterative || cfg.use_reinjection || cfg.use_reheat;
  if (cfg.variante == VarianteALNSSPL::A3 && !has_a3_specific_flags &&
      !any_explicit_master_flags) {
    cfg.use_master_final = true;
    cfg.use_master_iterative = true;
    cfg.use_reinjection = true;
    cfg.use_reheat = true;
    cfg.use_dual_customer = true;
    cfg.use_dual_depot = true;
    cfg.use_reduced_cost_pruning = true;
  }
  return cfg;
}

std::string repairer_name(int idx) {
  switch (idx) {
  case 0: return "greedy_repair";
  case 1: return "regret2_repair";
  default: return "repair_" + std::to_string(idx);
  }
}

TraceEvent basic_event(int iteration, double elapsed_sec, double current_cost, double best_cost,
                       const std::string &event_type, const std::string &op_destroy,
                       const std::string &op_repair, bool accepted, double temperature,
                       int pool_size) {
  TraceEvent ev;
  ev.iteration = iteration;
  ev.elapsed_sec = elapsed_sec;
  ev.current_cost = current_cost;
  ev.best_cost = best_cost;
  ev.event_type = event_type;
  ev.operator_destroy = op_destroy;
  ev.operator_repair = op_repair;
  ev.accepted = accepted;
  ev.temperature = temperature;
  ev.pool_size = pool_size;
  return ev;
}

void attach_iteration_metrics(TraceEvent &ev, bool dual_guided_selected,
                              const std::string &destroy_operator_selected,
                              const std::string &destroy_operator_executed,
                              double objective_before_destroy,
                              double objective_after_repair,
                              double gain_after_repair_pct,
                              int iterations_since_best,
                              double seconds_since_best) {
  ev.dual_guided_selected = dual_guided_selected;
  ev.destroy_operator_selected = destroy_operator_selected;
  ev.destroy_operator_executed = destroy_operator_executed;
  ev.objective_before_destroy = objective_before_destroy;
  ev.objective_after_repair = objective_after_repair;
  ev.gain_after_repair_pct = gain_after_repair_pct;
  ev.iterations_since_best = iterations_since_best;
  ev.seconds_since_best = seconds_since_best;
}

struct GateSignals {
  bool applicable = false;
  bool passed = false;
  double density = -1.0;
  double jaccard = -1.0;
  double cosine = -1.0;
  std::string failure_reason;
};

static void attach_gate_signals(TraceEvent &ev, const GateSignals &gs) {
  ev.dual_gate_applicable = gs.applicable;
  ev.dual_gate_passed = gs.passed;
  ev.dual_gate_density = gs.density;
  ev.dual_gate_jaccard = gs.jaccard;
  ev.dual_gate_cosine = gs.cosine;
  ev.dual_gate_failure_reason = gs.failure_reason;
}

static void attach_context_gate_signals(TraceEvent &ev, bool applicable, bool passed,
                                        const std::string &failure_reason) {
  ev.context_gate_applicable = applicable;
  ev.context_gate_passed = passed;
  ev.context_gate_failure_reason = failure_reason;
}

double elapsed_since(const std::chrono::steady_clock::time_point &t0) {
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}

bool stop_by_time(const ConfigALNSSPL &cfg, double elapsed_sec) {
  return cfg.config_alns.stopping_mode == ALNSStoppingMode::WallTime &&
         cfg.config_alns.time_limit_sec > 0.0 && elapsed_sec >= cfg.config_alns.time_limit_sec;
}

// ---------------------------------------------------------------------------
// Stability utilities (between consecutive dual calls)
// ---------------------------------------------------------------------------

static double spearman_correlation(const std::vector<double> &a, const std::vector<double> &b) {
  const int n = static_cast<int>(std::min(a.size(), b.size()));
  if (n < 2) return 0.0;
  std::vector<int> ia(n), ib(n);
  std::iota(ia.begin(), ia.end(), 0);
  std::iota(ib.begin(), ib.end(), 0);
  std::sort(ia.begin(), ia.end(), [&](int x, int y) { return a[x] > a[y]; });
  std::sort(ib.begin(), ib.end(), [&](int x, int y) { return b[x] > b[y]; });
  std::vector<double> ra(n), rb(n);
  for (int i = 0; i < n; ++i) { ra[ia[i]] = i + 1.0; rb[ib[i]] = i + 1.0; }
  double sum_d2 = 0.0;
  for (int i = 0; i < n; ++i) { double d = ra[i] - rb[i]; sum_d2 += d * d; }
  return 1.0 - 6.0 * sum_d2 / static_cast<double>(n * (static_cast<long long>(n) * n - 1));
}

static double cosine_similarity(const std::vector<double> &a, const std::vector<double> &b) {
  const int n = static_cast<int>(std::min(a.size(), b.size()));
  double dot = 0.0, na2 = 0.0, nb2 = 0.0;
  for (int i = 0; i < n; ++i) { dot += a[i]*b[i]; na2 += a[i]*a[i]; nb2 += b[i]*b[i]; }
  if (na2 < 1e-18 || nb2 < 1e-18) return 0.0;
  return dot / (std::sqrt(na2) * std::sqrt(nb2));
}

static double jaccard_topk(const std::vector<double> &a, const std::vector<double> &b, double pct) {
  const int n = static_cast<int>(std::min(a.size(), b.size()));
  if (n < 1) return 0.0;
  const int k = std::max(1, static_cast<int>(std::ceil(pct * n)));
  std::vector<int> ia(n), ib(n);
  std::iota(ia.begin(), ia.end(), 0);
  std::iota(ib.begin(), ib.end(), 0);
  std::partial_sort(ia.begin(), ia.begin() + k, ia.end(), [&](int x, int y) { return a[x] > a[y]; });
  std::partial_sort(ib.begin(), ib.begin() + k, ib.end(), [&](int x, int y) { return b[x] > b[y]; });
  std::set<int> sa(ia.begin(), ia.begin() + k);
  int inter = 0;
  for (int i = 0; i < k; ++i) if (sa.count(ib[i])) ++inter;
  return static_cast<double>(inter) / static_cast<double>(2 * k - inter);
}

// ---------------------------------------------------------------------------

struct GuidanceState {
  bool duales_disponibles = false;
  std::vector<double> raw_customer_duals;
  std::vector<double> smoothed_customer_duals;
  std::vector<double> depot_duals;
  std::unordered_map<std::string, double> exact_route_reduced_costs;
  std::vector<double> depot_capacity_slacks;
  std::vector<std::string> latest_master_keys;
  // Previous call's duals for stability computation
  std::vector<double> prev_customer_duals;
  std::vector<double> prev_depot_duals;
  double last_dual_update_elapsed_sec = -1.0;
  int last_dual_update_iter = -1;
  // Reliability-aware guidance (A3C-S / A3D-S)
  std::vector<double> prev_smoothed_customer_duals;
  std::vector<double> smoothed_depot_duals;
  std::vector<double> prev_smoothed_depot_duals;
};

// Gate: density >= threshold AND Jaccard(top-20%) >= threshold on smoothed customer duals.
// Returns true (pass) and updates stats. First call always bypasses.
static bool compute_customer_gate(const GuidanceState &g, const ConfigALNSSPL &cfg,
                                  ALNSSPLRunStats &stats, int n_clients) {
  ++stats.a3cs_gate_evaluated;
  if (g.prev_smoothed_customer_duals.empty()) {
    ++stats.a3cs_first_call_bypass;
    ++stats.a3cs_gate_passed;
    return true;
  }
  const int lim = std::min(n_clients + 1, static_cast<int>(g.smoothed_customer_duals.size()));
  int positive = 0;
  for (int i = 1; i < lim; ++i)
    if (g.smoothed_customer_duals[i] > 0.0) ++positive;
  const double density = (n_clients > 0) ? static_cast<double>(positive) / n_clients : 0.0;
  const int prev_lim = std::min(n_clients + 1, static_cast<int>(g.prev_smoothed_customer_duals.size()));
  std::vector<double> cur(g.smoothed_customer_duals.begin() + 1, g.smoothed_customer_duals.begin() + lim);
  std::vector<double> prv(g.prev_smoothed_customer_duals.begin() + 1,
                          g.prev_smoothed_customer_duals.begin() + prev_lim);
  if (prv.size() < cur.size()) prv.resize(cur.size(), 0.0);
  const double jaccard = jaccard_topk(cur, prv, 0.20);
  const bool density_ok = density >= cfg.stabilized_customer_density_threshold;
  const bool jaccard_ok = cfg.stabilized_customer_jaccard_threshold <= 0.0 ||
                          jaccard >= cfg.stabilized_customer_jaccard_threshold;
  if (density_ok && jaccard_ok) { ++stats.a3cs_gate_passed; return true; }
  if (!density_ok && !jaccard_ok) ++stats.a3cs_gate_failed_both;
  else if (!density_ok)           ++stats.a3cs_gate_failed_density;
  else                            ++stats.a3cs_gate_failed_jaccard;
  return false;
}

// Gate: cosine(smoothed_depot_duals_t, smoothed_depot_duals_{t-1}) >= threshold.
// Returns true (pass) and updates stats. First call always bypasses.
static bool compute_depot_gate(const GuidanceState &g, const ConfigALNSSPL &cfg,
                               ALNSSPLRunStats &stats) {
  ++stats.a3ds_gate_evaluated;
  if (g.prev_smoothed_depot_duals.empty()) {
    ++stats.a3ds_first_call_bypass;
    ++stats.a3ds_gate_passed;
    return true;
  }
  const double cosine = cosine_similarity(g.smoothed_depot_duals, g.prev_smoothed_depot_duals);
  const bool cosine_ok = cfg.stabilized_depot_cosine_threshold <= 0.0 ||
                         cosine >= cfg.stabilized_depot_cosine_threshold;
  if (cosine_ok) { ++stats.a3ds_gate_passed; return true; }
  ++stats.a3ds_gate_failed_cosine;
  return false;
}

// Per-segment operator comparison stats (reset each `segmento` iterations)
struct SegmentStats {
  int dual_guided_calls = 0;
  int dual_guided_improvements = 0;
  double dual_guided_gain_sum = 0.0;
  int conventional_calls = 0;
  int conventional_improvements = 0;
  double conventional_gain_sum = 0.0;
  void reset() { *this = SegmentStats{}; }
};

PoolStateMetadata make_pool_metadata(int state_id, const std::string &source) {
  PoolStateMetadata meta;
  meta.state_id = state_id;
  meta.source = source;
  return meta;
}

MasterCallDetail build_master_call_detail(const MasterSolveResult &master,
                                          const MasterSnapshot &snapshot,
                                          const RoutePool &pool,
                                          int master_call_id,
                                          int iteration,
                                          double elapsed_sec,
                                          bool final_pass,
                                          const std::string &reason) {
  MasterCallDetail detail;
  detail.master_call_id = master_call_id;
  detail.iteration = iteration;
  detail.elapsed_sec = elapsed_sec;
  detail.final_pass = final_pass;
  detail.reason = reason;
  const RoutePoolSnapshotStats pool_stats = pool.snapshot_stats();
  detail.pool_unique_routes = pool_stats.unique_routes;
  detail.pool_total_observations = pool_stats.total_observations;
  detail.pool_distinct_parent_states = pool_stats.distinct_parent_states;
  detail.pool_duplicate_rate = pool_stats.duplicate_rate;
  detail.customer_duals = master.customer_duals;
  for (int dep_id = 0; dep_id < static_cast<int>(master.depot_duals.size()); ++dep_id) {
    if (dep_id <= 0) {
      continue;
    }
    if (dep_id >= static_cast<int>(master.depot_capacity_slacks.size())) {
      continue;
    }
    if (master.depot_duals[dep_id] == 0.0 && master.depot_capacity_slacks[dep_id] == 0.0) {
      continue;
    }
    detail.depot_duals.push_back({dep_id, master.depot_duals[dep_id], master.depot_capacity_slacks[dep_id]});
  }
  std::set<int> parent_states;
  int reused_routes = 0;
  int multi_parent_routes = 0;
  for (std::size_t idx : master.selected_indices) {
    if (idx >= snapshot.columnas.size()) {
      continue;
    }
    const auto &col = snapshot.columnas[idx];
    SelectedRouteDetail route_detail;
    route_detail.route_key = col.clave_canonica;
    route_detail.depot_id = col.depot_id;
    route_detail.clientes = col.clientes_ruta;
    route_detail.route_cost = col.costo_ruta;
    route_detail.reduced_cost = idx < master.exact_route_reduced_costs.size()
                                    ? master.exact_route_reduced_costs[idx]
                                    : 0.0;
    route_detail.observations = col.observaciones;
    route_detail.parent_state_count = static_cast<int>(col.parent_state_ids.size());
    route_detail.source_initial_count = col.source_initial_count;
    route_detail.source_alns_count = col.source_alns_count;
    route_detail.source_master_count = col.source_master_count;
    if (col.observaciones > 1) {
      reused_routes += 1;
    }
    if (col.parent_state_ids.size() > 1) {
      multi_parent_routes += 1;
    }
    for (int state_id : col.parent_state_ids) {
      if (state_id > 0) {
        parent_states.insert(state_id);
      }
    }
    detail.selected_routes.push_back(std::move(route_detail));
  }
  detail.selected_route_count = static_cast<int>(detail.selected_routes.size());
  detail.selected_parent_state_count = static_cast<int>(parent_states.size());
  if (detail.selected_route_count > 0) {
    detail.selected_multi_parent_route_rate =
        static_cast<double>(multi_parent_routes) / static_cast<double>(detail.selected_route_count);
    detail.selected_reused_route_rate =
        static_cast<double>(reused_routes) / static_cast<double>(detail.selected_route_count);
  }
  return detail;
}

std::vector<std::string> claves_estado(const EstadoLRP &estado) {
  std::vector<std::string> claves;
  for (const auto &[dep, lista] : estado.rutas) {
    for (const auto &ruta : lista) {
      if (!ruta.clientes.empty()) {
        claves.push_back(build_route_key(dep, ruta.clientes));
      }
    }
  }
  return claves;
}

void podar_pool_si_hace_falta(RoutePool &pool, const ConfigALNSSPL &cfg,
                              const EstadoLRP &mejor_estado,
                              const GuidanceState &guidance,
                              ALNSSPLRunStats &stats) {
  if (cfg.pool_max_columnas == 0 || pool.size() <= cfg.pool_max_columnas) {
    return;
  }

  RoutePoolPruneConfig prune_cfg;
  prune_cfg.max_columnas = cfg.pool_max_columnas;
  prune_cfg.fraccion_prune = cfg.pool_prune_fraction;
  if (cfg.use_reduced_cost_pruning) {
    prune_cfg.customer_duals = guidance.raw_customer_duals;
    prune_cfg.depot_duals = guidance.depot_duals;
    prune_cfg.exact_route_reduced_costs = guidance.exact_route_reduced_costs;
  }
  prune_cfg.protected_best_keys = claves_estado(mejor_estado);
  prune_cfg.protected_master_keys = guidance.latest_master_keys;
  const auto prune_start = std::chrono::steady_clock::now();
  RoutePoolPruneStats prune = pool.podar(prune_cfg);
  stats.time_pool_prune +=
      std::chrono::duration<double>(std::chrono::steady_clock::now() - prune_start).count();
  if (prune.pruned) {
    stats.pool_prunings += 1;
    stats.pool_columns_removed += prune.removed;
    stats.pool_used_dual_pruning = stats.pool_used_dual_pruning || prune.used_duals;
  }
}

std::vector<int> clientes_ruteados(const EstadoLRP &estado) {
  std::vector<int> clientes;
  for (const auto &[dep, lista] : estado.rutas) {
    (void)dep;
    for (const auto &ruta : lista) {
      for (int cliente : ruta.clientes) {
        clientes.push_back(cliente);
      }
    }
  }
  return clientes;
}

int cantidad_remocion_clientes(const EstadoLRP &estado, int num_ruteados) {
  return std::min(num_ruteados,
                  std::max(1, static_cast<int>(estado.datos->num_clientes * 0.20)));
}

double costo_ruta_actual(const EstadoLRP &estado, const Ruta &ruta) {
  if (ruta.clientes.empty()) {
    return 0.0;
  }
  const int idx_dep = ruta.id_deposito - 1;
  double costo = estado.datos->F;
  costo += (*estado.matriz)[idx_dep][ruta.clientes.front() - 1];
  for (int i = 0; i + 1 < static_cast<int>(ruta.clientes.size()); ++i) {
    costo += (*estado.matriz)[ruta.clientes[i] - 1][ruta.clientes[i + 1] - 1];
  }
  costo += (*estado.matriz)[ruta.clientes.back() - 1][idx_dep];
  return costo;
}

struct InsercionEval {
  double eval = std::numeric_limits<double>::infinity();
  double delta_cost = std::numeric_limits<double>::infinity();
  int dep_id = -1;
  int route_idx = -1;
  int pos = -1;
  bool used_bonus = false;
  double resulting_rc = 0.0;
};

std::unordered_map<int, double> carga_depositos(const EstadoLRP &estado) {
  std::unordered_map<int, double> carga_dep;
  for (int dep_id : estado.depositos_abiertos) {
    double carga = 0.0;
    for (const auto &ruta : estado.rutas.at(dep_id)) {
      for (int c : ruta.clientes) {
        carga += estado.datos->clientes[c - 1].demanda;
      }
    }
    carga_dep[dep_id] = carga;
  }
  return carga_dep;
}

InsercionEval evaluar_mejor_insercion_dual(int cliente, const EstadoLRP &estado,
                                           const GuidanceState &guidance,
                                           const ConfigALNSSPL &cfg,
                                           bool use_bonus,
                                           double lambda_scale,
                                           int *evaluated_positions,
                                           double *mean_delta_cost) {
  const Matriz &mat = *estado.matriz;
  const double Q = estado.datos->Q;
  const double F = estado.datos->F;
  const int nc = estado.datos->num_clientes;
  const int idx_c = cliente - 1;
  const double dem_c = estado.datos->clientes[idx_c].demanda;
  const auto carga_dep = carga_depositos(estado);
  double max_pi = 0.0;
  for (int c = 1; c <= estado.datos->num_clientes && c < static_cast<int>(guidance.smoothed_customer_duals.size()); ++c) {
    max_pi = std::max(max_pi, guidance.smoothed_customer_duals[c]);
  }
  double max_abs_mu = 0.0;
  for (int dep_id : estado.depositos_abiertos) {
    if (dep_id < static_cast<int>(guidance.depot_duals.size())) {
      max_abs_mu = std::max(max_abs_mu, std::abs(guidance.depot_duals[dep_id]));
    }
  }
  const double alpha = std::clamp(cfg.dual_repair_alpha, 0.0, 1.0);
  const double beta = std::clamp(cfg.dual_repair_beta, 0.0, 1.0);
  const double weight_sum = std::max(alpha + beta, 1e-12);
  const double effective_lambda = cfg.dual_repair_lambda * lambda_scale;

  InsercionEval best;
  InsercionEval best_fb;
  double delta_sum = 0.0;
  int delta_count = 0;
  for (int dep_id : estado.depositos_abiertos) {
    const int idx_dep = dep_id - 1;
    const int dep_idx = dep_id - nc - 1;
    const double cap_dep = estado.datos->depositos[dep_idx].capacidad;
    const bool dep_tiene_espacio = (carga_dep.at(dep_id) + dem_c <= cap_dep + 1e-9);
    const auto &lista = estado.rutas.at(dep_id);
    const double mu_abs = dep_id < static_cast<int>(guidance.depot_duals.size())
                              ? std::abs(guidance.depot_duals[dep_id])
                              : 0.0;
    const double norm_mu = max_abs_mu > 1e-12 ? mu_abs / max_abs_mu : 0.0;
    const double pi_j = cliente < static_cast<int>(guidance.smoothed_customer_duals.size())
                            ? guidance.smoothed_customer_duals[cliente]
                            : 0.0;
    const double norm_pi = max_pi > 1e-12 ? pi_j / max_pi : 0.0;
    const double bonus = use_bonus ? (alpha * norm_pi + beta * norm_mu) / weight_sum : 0.0;

    for (int ri = 0; ri < static_cast<int>(lista.size()); ++ri) {
      const auto &ruta = lista[ri];
      if (demanda_ruta_externa(ruta, *estado.datos) + dem_c > Q) {
        continue;
      }
      for (int pos = 0; pos <= static_cast<int>(ruta.clientes.size()); ++pos) {
        int prev = (pos == 0) ? idx_dep : ruta.clientes[pos - 1] - 1;
        int next = (pos == static_cast<int>(ruta.clientes.size())) ? idx_dep : ruta.clientes[pos] - 1;
        const double delta = mat[prev][idx_c] + mat[idx_c][next] - mat[prev][next];
        delta_sum += delta;
        delta_count += 1;
        const double eval = delta - effective_lambda * bonus;
        if (evaluated_positions != nullptr) {
          (*evaluated_positions) += 1;
        }
        InsercionEval cand{eval, delta, dep_id, ri, pos, use_bonus, 0.0};
        if (dep_id < static_cast<int>(guidance.depot_duals.size())) {
          const double route_sum_pi = [&]() {
            double s = pi_j;
            for (int c : ruta.clientes) s += (c < static_cast<int>(guidance.smoothed_customer_duals.size()) ? guidance.smoothed_customer_duals[c] : 0.0);
            return s;
          }();
          cand.resulting_rc = (costo_ruta_actual(estado, ruta) + delta) - route_sum_pi - guidance.depot_duals[dep_id];
        }
        if (dep_tiene_espacio && cand.eval < best.eval) best = cand;
        if (cand.eval < best_fb.eval) best_fb = cand;
      }
    }

    const double delta_new = mat[idx_dep][idx_c] * 2.0 + F;
    delta_sum += delta_new;
    delta_count += 1;
    const double eval_new = delta_new - effective_lambda * bonus;
    if (evaluated_positions != nullptr) {
      (*evaluated_positions) += 1;
    }
    InsercionEval cand{eval_new, delta_new, dep_id, -1, 0, use_bonus,
                       delta_new - pi_j - (dep_id < static_cast<int>(guidance.depot_duals.size()) ? guidance.depot_duals[dep_id] : 0.0)};
    if (dep_tiene_espacio && cand.eval < best.eval) best = cand;
    if (cand.eval < best_fb.eval) best_fb = cand;
  }
  if (mean_delta_cost != nullptr) {
    *mean_delta_cost = delta_count > 0 ? delta_sum / static_cast<double>(delta_count) : 0.0;
  }
  if (best.dep_id == -1) return best_fb;
  return best;
}

void aplicar_insercion_local(EstadoLRP &estado, int cliente, const InsercionEval &ins) {
  if (ins.route_idx == -1) {
    estado.rutas[ins.dep_id].push_back(Ruta(ins.dep_id, {cliente}));
  } else {
    auto &ruta = estado.rutas[ins.dep_id][ins.route_idx];
    ruta.clientes.insert(ruta.clientes.begin() + ins.pos, cliente);
  }
  estado.no_asignados.erase(
      std::find(estado.no_asignados.begin(), estado.no_asignados.end(), cliente));
}

EstadoLRP dual_guided_greedy_repair(EstadoLRP estado, std::mt19937 &rng,
                                    const GuidanceState &guidance,
                                    const ConfigALNSSPL &cfg,
                                    ALNSSPLRunStats &stats) {
  std::shuffle(estado.no_asignados.begin(), estado.no_asignados.end(), rng);
  bool dual_bonus = guidance.duales_disponibles && !guidance.smoothed_customer_duals.empty();
  while (!estado.no_asignados.empty()) {
    const int cliente = estado.no_asignados[0];
    int sampled_positions = 0;
    double mean_delta_cost = 0.0;
    const InsercionEval pure = evaluar_mejor_insercion_dual(cliente, estado, guidance, cfg, false, 0.0,
                                                            dual_bonus ? &sampled_positions : nullptr,
                                                            dual_bonus ? &mean_delta_cost : nullptr);
    if (pure.dep_id == -1) break;
    double lambda_scale = dual_bonus && sampled_positions > 0
                              ? std::max(mean_delta_cost, pure.delta_cost)
                              : 0.0;
    const InsercionEval chosen = evaluar_mejor_insercion_dual(cliente, estado, guidance, cfg, dual_bonus,
                                                              lambda_scale, nullptr, nullptr);
    if (chosen.dep_id == -1) break;
    stats.dual_repair_insertions += 1;
    if (dual_bonus) stats.dual_repair_bonus_active += 1;
    if (dual_bonus && (chosen.dep_id != pure.dep_id || chosen.route_idx != pure.route_idx || chosen.pos != pure.pos)) {
      stats.dual_repair_decision_inversions += 1;
    }
    if (chosen.route_idx == -1) stats.dual_repair_new_routes += 1;
    if (chosen.resulting_rc < 0.0) stats.dual_repair_negative_rc_routes += 1;
    aplicar_insercion_local(estado, cliente, chosen);
  }
  return estado;
}

EstadoLRP dual_guided_regret2_repair(EstadoLRP estado, std::mt19937 &rng,
                                     const GuidanceState &guidance,
                                     const ConfigALNSSPL &cfg,
                                     ALNSSPLRunStats &stats) {
  (void)rng;
  const bool dual_bonus = guidance.duales_disponibles && !guidance.smoothed_customer_duals.empty();
  while (!estado.no_asignados.empty()) {
    int chosen_cliente = -1;
    InsercionEval chosen_ins;
    double best_regret = -std::numeric_limits<double>::infinity();
    for (int cliente : estado.no_asignados) {
      int sampled_positions = 0;
      double mean_delta_cost = 0.0;
      InsercionEval pure = evaluar_mejor_insercion_dual(cliente, estado, guidance, cfg, false, 0.0,
                                                        dual_bonus ? &sampled_positions : nullptr,
                                                        dual_bonus ? &mean_delta_cost : nullptr);
      if (pure.dep_id == -1) continue;
      double lambda_scale = dual_bonus && sampled_positions > 0
                                ? std::max(mean_delta_cost, pure.delta_cost)
                                : 0.0;
      std::vector<double> evals;
      const Matriz &mat = *estado.matriz;
      const double Q = estado.datos->Q;
      const double F = estado.datos->F;
      const int nc = estado.datos->num_clientes;
      const int idx_c = cliente - 1;
      const double dem_c = estado.datos->clientes[idx_c].demanda;
      const auto cargas = carga_depositos(estado);
      double max_pi = 0.0, max_abs_mu = 0.0;
      for (int c = 1; c <= estado.datos->num_clientes && c < static_cast<int>(guidance.smoothed_customer_duals.size()); ++c) max_pi = std::max(max_pi, guidance.smoothed_customer_duals[c]);
      for (int dep : estado.depositos_abiertos) if (dep < static_cast<int>(guidance.depot_duals.size())) max_abs_mu = std::max(max_abs_mu, std::abs(guidance.depot_duals[dep]));
      const double alpha = std::clamp(cfg.dual_repair_alpha, 0.0, 1.0);
      const double beta = std::clamp(cfg.dual_repair_beta, 0.0, 1.0);
      const double weight_sum = std::max(alpha + beta, 1e-12);
      const double pi_j = cliente < static_cast<int>(guidance.smoothed_customer_duals.size()) ? guidance.smoothed_customer_duals[cliente] : 0.0;
      const double norm_pi = max_pi > 1e-12 ? pi_j / max_pi : 0.0;
      for (int dep_id : estado.depositos_abiertos) {
        int idx_dep = dep_id - 1;
        int dep_idx = dep_id - nc - 1;
        double cap_dep = estado.datos->depositos[dep_idx].capacidad;
        bool dep_space = (cargas.at(dep_id) + dem_c <= cap_dep + 1e-9);
        (void)dep_space;
        const auto &lista = estado.rutas.at(dep_id);
        const double mu_abs = dep_id < static_cast<int>(guidance.depot_duals.size()) ? std::abs(guidance.depot_duals[dep_id]) : 0.0;
        const double norm_mu = max_abs_mu > 1e-12 ? mu_abs / max_abs_mu : 0.0;
        const double bonus = dual_bonus ? (alpha * norm_pi + beta * norm_mu) / weight_sum : 0.0;
        for (int ri = 0; ri < static_cast<int>(lista.size()); ++ri) {
          const auto &ruta = lista[ri];
          if (demanda_ruta_externa(ruta, *estado.datos) + dem_c > Q) continue;
          for (int pos = 0; pos <= static_cast<int>(ruta.clientes.size()); ++pos) {
            int prev = (pos == 0) ? idx_dep : ruta.clientes[pos - 1] - 1;
            int next = (pos == static_cast<int>(ruta.clientes.size())) ? idx_dep : ruta.clientes[pos] - 1;
            double delta = mat[prev][idx_c] + mat[idx_c][next] - mat[prev][next];
            evals.push_back(delta - cfg.dual_repair_lambda * lambda_scale * bonus);
          }
        }
        evals.push_back(mat[idx_dep][idx_c] * 2.0 + F - cfg.dual_repair_lambda * lambda_scale * bonus);
      }
      if (evals.empty()) continue;
      std::sort(evals.begin(), evals.end());
      double regret = evals.size() >= 2 ? evals[1] - evals[0] : std::numeric_limits<double>::infinity();
      InsercionEval chosen = evaluar_mejor_insercion_dual(cliente, estado, guidance, cfg, dual_bonus,
                                                          lambda_scale, nullptr, nullptr);
      if (regret > best_regret) {
        best_regret = regret;
        chosen_cliente = cliente;
        chosen_ins = chosen;
      }
    }
    if (chosen_cliente == -1 || chosen_ins.dep_id == -1) break;
    int sampled_positions = 0;
    double mean_delta_cost = 0.0;
    InsercionEval pure = evaluar_mejor_insercion_dual(chosen_cliente, estado, guidance, cfg, false, 0.0,
                                                      dual_bonus ? &sampled_positions : nullptr,
                                                      dual_bonus ? &mean_delta_cost : nullptr);
    stats.dual_repair_insertions += 1;
    if (dual_bonus) stats.dual_repair_bonus_active += 1;
    if (dual_bonus && (chosen_ins.dep_id != pure.dep_id || chosen_ins.route_idx != pure.route_idx || chosen_ins.pos != pure.pos)) {
      stats.dual_repair_decision_inversions += 1;
    }
    if (chosen_ins.route_idx == -1) stats.dual_repair_new_routes += 1;
    if (chosen_ins.resulting_rc < 0.0) stats.dual_repair_negative_rc_routes += 1;
    aplicar_insercion_local(estado, chosen_cliente, chosen_ins);
  }
  return estado;
}

void remover_cliente(EstadoLRP &estado, int cliente) {
  for (auto &[dep, lista] : estado.rutas) {
    (void)dep;
    for (auto &ruta : lista) {
      auto it = std::find(ruta.clientes.begin(), ruta.clientes.end(), cliente);
      if (it != ruta.clientes.end()) {
        ruta.clientes.erase(it);
        estado.no_asignados.push_back(cliente);
        return;
      }
    }
  }
}

void limpiar_rutas_vacias(EstadoLRP &estado) {
  for (auto &[dep, lista] : estado.rutas) {
    lista.erase(std::remove_if(lista.begin(), lista.end(),
                               [](const Ruta &ruta) { return ruta.clientes.empty(); }),
                lista.end());
  }
}

EstadoLRP dual_guided_customer_removal(EstadoLRP estado, std::mt19937 &rng,
                                       const GuidanceState &guidance,
                                       ALNSSPLRunStats &stats) {
  if (!guidance.duales_disponibles || guidance.smoothed_customer_duals.empty()) {
    stats.dual_guided_fallback_calls += 1;
    return random_removal(std::move(estado), rng);
  }

  std::vector<int> ruteados = clientes_ruteados(estado);
  if (ruteados.empty()) {
    return estado;
  }

  const int q = cantidad_remocion_clientes(estado, static_cast<int>(ruteados.size()));
  double max_dual = 0.0;
  const auto scoring_start = std::chrono::steady_clock::now();
  for (int cliente : ruteados) {
    max_dual = std::max(max_dual, guidance.smoothed_customer_duals[cliente]);
  }
  if (max_dual <= 1e-12) {
    stats.dual_guided_fallback_calls += 1;
    return random_removal(std::move(estado), rng);
  }

  std::uniform_real_distribution<double> ruido(0.8, 1.2);
  std::vector<std::pair<double, int>> scores;
  scores.reserve(ruteados.size());
  for (int cliente : ruteados) {
    const double dual = guidance.smoothed_customer_duals[cliente];
    scores.push_back({(dual / max_dual) * ruido(rng), cliente});
  }
  std::sort(scores.begin(), scores.end(),
            [](const auto &a, const auto &b) { return a.first > b.first; });
  stats.time_dual_scoring +=
      std::chrono::duration<double>(std::chrono::steady_clock::now() - scoring_start).count();

  stats.dual_guided_active_calls += 1;
  std::set<int> removidos;
  for (const auto &[score, cliente] : scores) {
    (void)score;
    if (static_cast<int>(removidos.size()) >= q) {
      break;
    }
    if (removidos.insert(cliente).second) {
      remover_cliente(estado, cliente);
    }
  }
  limpiar_rutas_vacias(estado);
  return estado;
}

EstadoLRP dual_guided_composite_removal(EstadoLRP estado, std::mt19937 &rng,
                                        const GuidanceState &guidance,
                                        const ConfigALNSSPL &cfg,
                                        ALNSSPLRunStats &stats) {
  if (!guidance.duales_disponibles || guidance.smoothed_customer_duals.empty()) {
    stats.composite_fallback_calls += 1;
    return random_removal(std::move(estado), rng);
  }

  std::vector<int> ruteados = clientes_ruteados(estado);
  if (ruteados.empty()) {
    return estado;
  }

  const int q = cantidad_remocion_clientes(estado, static_cast<int>(ruteados.size()));
  const double Q = std::max(estado.datos->Q, 1e-12);
  double max_pi = 0.0;
  double max_abs_mu = 0.0;
  const auto scoring_start = std::chrono::steady_clock::now();
  for (const auto &[dep_id, rutas] : estado.rutas) {
    const double mu_abs = dep_id < static_cast<int>(guidance.depot_duals.size())
                              ? std::abs(guidance.depot_duals[dep_id])
                              : 0.0;
    max_abs_mu = std::max(max_abs_mu, mu_abs);
    for (const auto &ruta : rutas) {
      for (int cliente : ruta.clientes) {
        if (cliente >= 0 && cliente < static_cast<int>(guidance.smoothed_customer_duals.size())) {
          max_pi = std::max(max_pi, guidance.smoothed_customer_duals[cliente]);
        }
      }
    }
  }
  if (max_pi <= 1e-12) {
    stats.composite_fallback_calls += 1;
    return random_removal(std::move(estado), rng);
  }

  const double alpha = std::clamp(cfg.composite_alpha, 0.0, 1.0);
  const double beta = std::clamp(cfg.composite_beta, 0.0, 1.0);
  const double gamma = std::clamp(cfg.composite_gamma, 0.0, 1.0);
  const double weight_sum = std::max(alpha + beta + gamma, 1e-12);
  const double max_mu_scale = std::max(max_abs_mu, 1e-12);
  std::uniform_real_distribution<double> ruido(0.8, 1.2);
  std::vector<std::pair<double, int>> scores;
  scores.reserve(ruteados.size());
  for (const auto &[dep_id, rutas] : estado.rutas) {
    const double mu_abs = dep_id < static_cast<int>(guidance.depot_duals.size())
                              ? std::abs(guidance.depot_duals[dep_id])
                              : 0.0;
    const double norm_mu = mu_abs / max_mu_scale;
    for (const auto &ruta : rutas) {
      for (int cliente : ruta.clientes) {
        if (cliente <= 0 || cliente > estado.datos->num_clientes ||
            cliente >= static_cast<int>(guidance.smoothed_customer_duals.size())) {
          continue;
        }
        const double pi_j = guidance.smoothed_customer_duals[cliente];
        const double q_j = estado.datos->clientes[cliente - 1].demanda;
        const double norm_pi = pi_j / max_pi;
        const double norm_dem = q_j / Q;
        const double score = ((alpha * norm_pi) + (beta * norm_mu) + (gamma * norm_dem)) /
                             weight_sum * ruido(rng);
        scores.push_back({score, cliente});
      }
    }
  }
  if (scores.empty()) {
    stats.composite_fallback_calls += 1;
    return random_removal(std::move(estado), rng);
  }

  std::partial_sort(scores.begin(), scores.begin() + std::min(q, static_cast<int>(scores.size())),
                    scores.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
  stats.time_dual_scoring +=
      std::chrono::duration<double>(std::chrono::steady_clock::now() - scoring_start).count();

  stats.composite_active_calls += 1;
  std::set<int> removidos;
  for (int i = 0; i < std::min(q, static_cast<int>(scores.size())); ++i) {
    const int cliente = scores[i].second;
    if (removidos.insert(cliente).second) {
      remover_cliente(estado, cliente);
    }
  }
  limpiar_rutas_vacias(estado);
  return estado;
}

EstadoLRP reduced_cost_removal(EstadoLRP estado, std::mt19937 &rng,
                               const GuidanceState &guidance,
                               ALNSSPLRunStats &stats) {
  if (!guidance.duales_disponibles || guidance.smoothed_customer_duals.empty()) {
    stats.reduced_cost_fallback_calls += 1;
    return random_removal(std::move(estado), rng);
  }

  std::vector<int> ruteados = clientes_ruteados(estado);
  if (ruteados.empty()) {
    return estado;
  }

  const int q = cantidad_remocion_clientes(estado, static_cast<int>(ruteados.size()));
  const auto scoring_start = std::chrono::steady_clock::now();
  double max_rc_pos = 0.0;
  for (const auto &[dep_id, rutas] : estado.rutas) {
    for (const auto &ruta : rutas) {
      const std::string key = build_route_key(dep_id, ruta.clientes);
      double rc = 0.0;
      auto exact_it = guidance.exact_route_reduced_costs.find(key);
      if (exact_it != guidance.exact_route_reduced_costs.end()) {
        rc = exact_it->second;
      } else {
        double sum_pi = 0.0;
        for (int cliente : ruta.clientes) {
          if (cliente >= 0 && cliente < static_cast<int>(guidance.smoothed_customer_duals.size())) {
            sum_pi += guidance.smoothed_customer_duals[cliente];
          }
        }
        const double mu_dep = dep_id < static_cast<int>(guidance.depot_duals.size())
                                  ? guidance.depot_duals[dep_id]
                                  : 0.0;
        const double demanda = demanda_ruta_externa(ruta, *estado.datos);
        rc = costo_ruta_actual(estado, ruta) - sum_pi - demanda * mu_dep;
      }
      max_rc_pos = std::max(max_rc_pos, std::max(0.0, rc));
    }
  }
  if (max_rc_pos <= 1e-12) {
    stats.reduced_cost_fallback_calls += 1;
    return random_removal(std::move(estado), rng);
  }

  std::uniform_real_distribution<double> ruido(0.8, 1.2);
  std::vector<std::pair<double, int>> scores;
  scores.reserve(ruteados.size());
  for (const auto &[dep_id, rutas] : estado.rutas) {
    for (const auto &ruta : rutas) {
      const std::string key = build_route_key(dep_id, ruta.clientes);
      double rc = 0.0;
      auto exact_it = guidance.exact_route_reduced_costs.find(key);
      if (exact_it != guidance.exact_route_reduced_costs.end()) {
        rc = exact_it->second;
      } else {
        double sum_pi = 0.0;
        for (int cliente : ruta.clientes) {
          if (cliente >= 0 && cliente < static_cast<int>(guidance.smoothed_customer_duals.size())) {
            sum_pi += guidance.smoothed_customer_duals[cliente];
          }
        }
        const double mu_dep = dep_id < static_cast<int>(guidance.depot_duals.size())
                                  ? guidance.depot_duals[dep_id]
                                  : 0.0;
        const double demanda = demanda_ruta_externa(ruta, *estado.datos);
        rc = costo_ruta_actual(estado, ruta) - sum_pi - demanda * mu_dep;
      }
      const double score = std::max(0.0, rc) / max_rc_pos * ruido(rng);
      for (int cliente : ruta.clientes) {
        scores.push_back({score, cliente});
      }
    }
  }
  if (scores.empty()) {
    stats.reduced_cost_fallback_calls += 1;
    return random_removal(std::move(estado), rng);
  }

  std::partial_sort(scores.begin(), scores.begin() + std::min(q, static_cast<int>(scores.size())),
                    scores.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
  stats.time_dual_scoring +=
      std::chrono::duration<double>(std::chrono::steady_clock::now() - scoring_start).count();

  stats.reduced_cost_active_calls += 1;
  std::set<int> removidos;
  for (int i = 0; i < std::min(q, static_cast<int>(scores.size())); ++i) {
    const int cliente = scores[i].second;
    if (removidos.insert(cliente).second) {
      remover_cliente(estado, cliente);
    }
  }
  limpiar_rutas_vacias(estado);
  return estado;
}

EstadoLRP reduced_cost_removal_weighted(EstadoLRP estado, std::mt19937 &rng,
                                        const GuidanceState &guidance,
                                        ALNSSPLRunStats &stats) {
  if (!guidance.duales_disponibles || guidance.smoothed_customer_duals.empty()) {
    stats.reduced_cost_fallback_calls += 1;
    return random_removal(std::move(estado), rng);
  }

  std::vector<int> ruteados = clientes_ruteados(estado);
  if (ruteados.empty()) {
    return estado;
  }

  const int q = cantidad_remocion_clientes(estado, static_cast<int>(ruteados.size()));
  const auto scoring_start = std::chrono::steady_clock::now();
  std::uniform_real_distribution<double> ruido(0.8, 1.2);
  std::vector<std::pair<double, int>> scores;
  scores.reserve(ruteados.size());
  for (const auto &[dep_id, rutas] : estado.rutas) {
    for (const auto &ruta : rutas) {
      double sum_pi = 0.0;
      for (int cliente : ruta.clientes) {
        if (cliente >= 0 && cliente < static_cast<int>(guidance.smoothed_customer_duals.size())) {
          sum_pi += guidance.smoothed_customer_duals[cliente];
        }
      }
      sum_pi = std::max(sum_pi, 1e-12);
      const std::string key = build_route_key(dep_id, ruta.clientes);
      double rc = 0.0;
      auto exact_it = guidance.exact_route_reduced_costs.find(key);
      if (exact_it != guidance.exact_route_reduced_costs.end()) {
        rc = exact_it->second;
      } else {
        const double mu_dep = dep_id < static_cast<int>(guidance.depot_duals.size())
                                  ? guidance.depot_duals[dep_id]
                                  : 0.0;
        const double demanda = demanda_ruta_externa(ruta, *estado.datos);
        rc = costo_ruta_actual(estado, ruta) - sum_pi - demanda * mu_dep;
      }
      if (rc <= 1e-12) {
        continue;
      }
      for (int cliente : ruta.clientes) {
        if (cliente < 0 || cliente >= static_cast<int>(guidance.smoothed_customer_duals.size())) {
          continue;
        }
        const double pi_j = guidance.smoothed_customer_duals[cliente];
        const double score = rc * (pi_j / sum_pi) * ruido(rng);
        scores.push_back({score, cliente});
      }
    }
  }
  if (scores.empty()) {
    stats.reduced_cost_fallback_calls += 1;
    return random_removal(std::move(estado), rng);
  }

  std::partial_sort(scores.begin(), scores.begin() + std::min(q, static_cast<int>(scores.size())),
                    scores.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
  stats.time_dual_scoring +=
      std::chrono::duration<double>(std::chrono::steady_clock::now() - scoring_start).count();

  stats.reduced_cost_active_calls += 1;
  std::set<int> removidos;
  for (int i = 0; i < std::min(q, static_cast<int>(scores.size())); ++i) {
    const int cliente = scores[i].second;
    if (removidos.insert(cliente).second) {
      remover_cliente(estado, cliente);
    }
  }
  limpiar_rutas_vacias(estado);
  return estado;
}

EstadoLRP dual_guided_depot_closing(EstadoLRP estado, std::mt19937 &rng,
                                    const GuidanceState &guidance,
                                    const ConfigALNSSPL &cfg, bool gate_open,
                                    ALNSSPLRunStats &stats) {
  if (!gate_open) {
    stats.dual_depot_gated_skips += 1;
    return route_removal(std::move(estado), rng);
  }

  if ((int)estado.depositos_abiertos.size() <= 1) {
    return estado;
  }

  if (!guidance.duales_disponibles || guidance.depot_duals.empty()) {
    stats.dual_depot_fallback_calls += 1;
    return depot_closing(std::move(estado), rng);
  }

  // Signal diagnostics: depot duals are useful only when capacity constraints are tense.
  double mu_min = 0.0;
  int nonzero = 0;
  int count = 0;
  for (int dep_id : estado.depositos_abiertos) {
    if (dep_id < static_cast<int>(guidance.depot_duals.size())) {
      const double mu_i = guidance.depot_duals[dep_id];
      mu_min = std::min(mu_min, mu_i);
      if (std::abs(mu_i) > 1e-12) {
        ++nonzero;
      }
      ++count;
    }
  }
  const double nonzero_pct = count > 0 ? 100.0 * static_cast<double>(nonzero) / count : 0.0;
  const double signal_strength = std::abs(mu_min);
  const bool signal_exists = !cfg.use_conditional_dual_depot_activation ||
                             (nonzero_pct >= cfg.depot_dual_min_nonzero_pct) ||
                             (signal_strength > cfg.depot_dual_min_signal_abs);
  if (!signal_exists) {
    stats.dual_depot_signal_skips += 1;
    stats.dual_depot_fallback_calls += 1;
    return depot_closing(std::move(estado), rng);
  }
  stats.dual_depot_signal_sum += signal_strength;

  double max_costo = 0.0;
  for (const auto &dep : estado.datos->depositos) {
    max_costo = std::max(max_costo, dep.costo_apertura);
  }
  if (max_costo <= 1e-12) {
    stats.dual_depot_fallback_calls += 1;
    return depot_closing(std::move(estado), rng);
  }

  std::uniform_real_distribution<double> ruido(0.9, 1.1);
  const auto scoring_start = std::chrono::steady_clock::now();
  std::vector<int> candidatos;
  std::vector<double> pesos;
  double total = 0.0;
  double mu_range = std::max(signal_strength, 1e-9);
  if (cfg.use_depot_dual_ema_scoring && !guidance.smoothed_depot_duals.empty()) {
    mu_range = 1e-9;
    for (int dep_id : estado.depositos_abiertos) {
      if (dep_id < static_cast<int>(guidance.smoothed_depot_duals.size())) {
        mu_range = std::max(mu_range, guidance.smoothed_depot_duals[dep_id]);
      }
    }
  }
  for (int dep_id : estado.depositos_abiertos) {
    const auto &dep = estado.datos->depositos[dep_id - estado.datos->num_clientes - 1];
    const double mu_i = dep_id < (int)guidance.depot_duals.size() ? guidance.depot_duals[dep_id] : 0.0;
    const double smoothed_mu_i = dep_id < (int)guidance.smoothed_depot_duals.size()
                                     ? guidance.smoothed_depot_duals[dep_id]
                                     : std::abs(mu_i);
    const double mu_normalized = cfg.use_depot_dual_ema_scoring
                                     ? smoothed_mu_i / mu_range
                                     : std::abs(mu_i) / mu_range;
    const double costo_norm = dep.costo_apertura / max_costo;
    const double eta = std::clamp(cfg.depot_dual_eta, 0.0, 1.0);
    const double score = (eta * mu_normalized + (1.0 - eta) * costo_norm) * ruido(rng);
    if (score > 0.0) {
      candidatos.push_back(dep_id);
      pesos.push_back(score);
      total += score;
    }
  }
  stats.time_dual_scoring +=
      std::chrono::duration<double>(std::chrono::steady_clock::now() - scoring_start).count();

  if (candidatos.empty() || total <= 1e-12) {
    stats.dual_depot_fallback_calls += 1;
    return depot_closing(std::move(estado), rng);
  }

  std::uniform_real_distribution<double> pick(0.0, total);
  double r = pick(rng);
  int dep_cerrar = candidatos.back();
  double acum = 0.0;
  for (std::size_t i = 0; i < candidatos.size(); ++i) {
    acum += pesos[i];
    if (r <= acum) {
      dep_cerrar = candidatos[i];
      break;
    }
  }

  for (const auto &ruta : estado.rutas[dep_cerrar]) {
    for (int c : ruta.clientes) {
      estado.no_asignados.push_back(c);
    }
  }
  estado.rutas.erase(dep_cerrar);
  estado.depositos_abiertos.erase(
      std::remove(estado.depositos_abiertos.begin(), estado.depositos_abiertos.end(), dep_cerrar),
      estado.depositos_abiertos.end());
  stats.dual_depot_active_calls += 1;
  return estado;
}

class RouletteWheel {
public:
  explicit RouletteWheel(int n_operadores)
      : n_(n_operadores), pesos_(n_operadores, 1.0), scores_(n_operadores, 0.0),
        usos_(n_operadores, 0) {}

  int seleccionar(std::mt19937 &rng) const {
    double total = std::accumulate(pesos_.begin(), pesos_.end(), 0.0);
    std::uniform_real_distribution<double> dist(0.0, total);
    double r = dist(rng), acum = 0.0;
    for (int i = 0; i < n_; ++i) {
      acum += pesos_[i];
      if (r <= acum) {
        return i;
      }
    }
    return n_ - 1;
  }

  void registrar(int i, double sigma) {
    scores_[i] += sigma;
    usos_[i] += 1;
  }

  void actualizar_pesos(double rho) {
    for (int i = 0; i < n_; ++i) {
      if (usos_[i] > 0) {
        pesos_[i] = pesos_[i] * (1.0 - rho) + rho * (scores_[i] / usos_[i]);
      }
      scores_[i] = 0.0;
      usos_[i] = 0;
    }
  }

  const std::vector<double> &pesos() const { return pesos_; }

private:
  int n_;
  std::vector<double> pesos_;
  std::vector<double> scores_;
  std::vector<int> usos_;
};

class ReheatableSA {
public:
  ReheatableSA(double t0, double t_end, double alpha)
      : temperatura_(t0), temperatura_inicial_(t0), temperatura_final_(t_end), alpha_(alpha) {
    if (alpha <= 0.0 || alpha >= 1.0) {
      throw std::invalid_argument("factor_enfriamiento debe estar en (0,1)");
    }
    if (t0 <= t_end) {
      throw std::invalid_argument("temperatura_inicial debe ser > temperatura_final");
    }
  }

  bool aceptar(double costo_nuevo, double costo_actual, std::mt19937 &rng) {
    if (costo_nuevo <= costo_actual) {
      return true;
    }
    double prob = std::exp(-(costo_nuevo - costo_actual) / temperatura_);
    std::uniform_real_distribution<double> dist(0.0, 1.0);
    return dist(rng) < prob;
  }

  void enfriar() { temperatura_ = std::max(temperatura_ * alpha_, temperatura_final_); }

  void reheatar(double factor) {
    if (factor <= 0.0) {
      return;
    }
    const double objetivo = std::min(temperatura_inicial_, temperatura_inicial_ * factor);
    temperatura_ = std::max(temperatura_, objetivo);
  }

  double temperatura() const { return temperatura_; }

private:
  double temperatura_;
  double temperatura_inicial_;
  double temperatura_final_;
  double alpha_;
};

struct MasterApplyResult {
  bool valid_solution_found = false;
  bool mejoro_actual = false;
  bool mejoro_global = false;
  bool reinjected = false;
  bool duales_actualizados = false;
  bool reheated = false;
  double cost_before_master = 0.0;
  double incumbent_before = 0.0;
  double incumbent_after = 0.0;
  double decoded_cost = 0.0;
  double cost_after_local_search = 0.0;
  double temperature_before = 0.0;
  double temperature_after = 0.0;
  MasterSnapshot snapshot_used;
  MasterSolveResult master_result;

  MasterApplyResult(const Matriz &mat, const InstanciaLRP &inst)
      : master_result(mat, inst) {}
};

struct PendingReheatEval {
  std::size_t event_index = 0;
  int iteration_trigger = 0;
  int target_iteration = 0;
  double best_cost_before = 0.0;
};

double relative_improvement_pct(double before, double after) {
  const double denom = std::max(1.0, std::abs(before));
  return 100.0 * (before - after) / denom;
}

MasterApplyResult aplicar_master(const ConfigALNSSPL &cfg, RoutePool &pool, int iteracion,
                                 bool final_pass, EstadoLRP &estado_actual,
                                    double &costo_actual, EstadoLRP &mejor_estado,
                                     double &mejor_costo,
                                     std::vector<std::pair<int, double>> &historial,
                                    ReheatableSA *sa, ALNSSPLRunStats &stats,
                                    GuidanceState *guidance, double remaining_time_sec,
                                    const std::string &master_call_reason) {
  MasterApplyResult aplicado(*mejor_estado.matriz, *mejor_estado.datos);
  aplicado.cost_before_master = costo_actual;
  aplicado.incumbent_before = mejor_costo;
  aplicado.temperature_before = sa != nullptr ? sa->temperatura() : 0.0;
  MasterConfig cfg_master = cfg.config_master;
  if (final_pass) {
    cfg_master.highs_time_limit_seg *= cfg.final_master_time_limit_multiplier;
    stats.final_master_invocado = true;
    stats.master_final_calls += 1;
    stats.final_master_time_limit_seg = cfg_master.highs_time_limit_seg;
  }
  if (remaining_time_sec <= 0.0) {
    if (final_pass) {
      remaining_time_sec = cfg_master.highs_time_limit_seg;
    } else {
    aplicado.temperature_after = aplicado.temperature_before;
    aplicado.master_result.master_call_reason = master_call_reason;
    return aplicado;
    }
  }
  if (final_pass) {
    cfg_master.highs_time_limit_seg = std::max(cfg_master.highs_time_limit_seg, remaining_time_sec);
  } else {
    cfg_master.highs_time_limit_seg = std::min(cfg_master.highs_time_limit_seg, remaining_time_sec);
  }

  const EstadoLRP &estado_protegido = final_pass ? mejor_estado : estado_actual;
  const auto build_start = std::chrono::steady_clock::now();
  MasterSnapshot snapshot = construir_snapshot_master(pool, estado_protegido, cfg_master);
  aplicado.snapshot_used = snapshot;
  stats.time_master_build +=
      std::chrono::duration<double>(std::chrono::steady_clock::now() - build_start).count();
  MasterSolveResult master =
      resolver_master_postproceso(snapshot, *mejor_estado.matriz, *mejor_estado.datos, cfg_master);
  master.master_call_reason = master_call_reason;

  aplicado.master_result = master;
  if (requiere_duales_lp(cfg)) {
    stats.dual_lp_calls_attempted += 1;
    if (master.lp_duals_valid) {
      stats.dual_lp_calls_succeeded += 1;
    } else if (master.lp_solve_time_sec <= 0.0) {
      stats.dual_lp_calls_missing_backend += 1;
    }
  }
  if (master.lp_duals_valid && guidance != nullptr) {
    const auto guidance_start = std::chrono::steady_clock::now();
    // Compute stability vs previous call before overwriting guidance
    if (!guidance->prev_customer_duals.empty()) {
      aplicado.master_result.dual_customer_spearman_prev =
          spearman_correlation(master.customer_duals, guidance->prev_customer_duals);
      aplicado.master_result.dual_customer_cosine_prev =
          cosine_similarity(master.customer_duals, guidance->prev_customer_duals);
      aplicado.master_result.dual_customer_top10_jaccard_prev =
          jaccard_topk(master.customer_duals, guidance->prev_customer_duals, 0.10);
      aplicado.master_result.dual_customer_top20_jaccard_prev =
          jaccard_topk(master.customer_duals, guidance->prev_customer_duals, 0.20);
    }
    if (!guidance->prev_depot_duals.empty()) {
      aplicado.master_result.dual_depot_spearman_prev =
          spearman_correlation(master.depot_duals, guidance->prev_depot_duals);
      aplicado.master_result.dual_depot_cosine_prev =
          cosine_similarity(master.depot_duals, guidance->prev_depot_duals);
    }
    guidance->prev_customer_duals = guidance->raw_customer_duals;
    guidance->prev_depot_duals = guidance->depot_duals;
    guidance->raw_customer_duals = master.customer_duals;
    guidance->depot_duals = master.depot_duals;
    guidance->depot_capacity_slacks = master.depot_capacity_slacks;
    guidance->exact_route_reduced_costs.clear();
    for (std::size_t i = 0; i < master.exact_route_reduced_costs.size() &&
                            i < aplicado.snapshot_used.columnas.size(); ++i) {
      if (i < aplicado.snapshot_used.columnas.size()) {
        guidance->exact_route_reduced_costs[aplicado.snapshot_used.columnas[i].clave_canonica] =
            master.exact_route_reduced_costs[i];
      }
    }
    guidance->prev_smoothed_customer_duals = guidance->smoothed_customer_duals;
    if (guidance->smoothed_customer_duals.empty()) {
      guidance->smoothed_customer_duals = master.customer_duals;
    } else {
      const double beta = std::clamp(cfg.dual_smoothing_beta, 0.0, 1.0);
      if (guidance->smoothed_customer_duals.size() < master.customer_duals.size()) {
        guidance->smoothed_customer_duals.resize(master.customer_duals.size(), 0.0);
      }
      for (std::size_t i = 0; i < master.customer_duals.size(); ++i) {
        guidance->smoothed_customer_duals[i] =
            beta * master.customer_duals[i] +
            (1.0 - beta) * guidance->smoothed_customer_duals[i];
      }
    }
    // EMA on |raw_mu| — only computed when EMA scoring or temporal gate need it
    if (cfg.use_depot_dual_ema_scoring || cfg.use_depot_dual_temporal_gate) {
      const double beta_d = std::clamp(cfg.depot_dual_ema_beta, 0.0, 1.0);
      const auto& raw_mu = master.depot_duals;
      guidance->prev_smoothed_depot_duals = guidance->smoothed_depot_duals;
      if (guidance->smoothed_depot_duals.empty()) {
        guidance->smoothed_depot_duals.resize(raw_mu.size());
        for (std::size_t j = 0; j < raw_mu.size(); ++j)
          guidance->smoothed_depot_duals[j] = std::abs(raw_mu[j]);
      } else {
        if (guidance->smoothed_depot_duals.size() < raw_mu.size())
          guidance->smoothed_depot_duals.resize(raw_mu.size(), 0.0);
        for (std::size_t j = 0; j < raw_mu.size(); ++j)
          guidance->smoothed_depot_duals[j] =
              beta_d * std::abs(raw_mu[j]) +
              (1.0 - beta_d) * guidance->smoothed_depot_duals[j];
      }
    }
    guidance->duales_disponibles = true;
    guidance->latest_master_keys = claves_estado(master.estado_decodificado);
    stats.duales_disponibles = true;
    aplicado.duales_actualizados = true;
    stats.time_master_guidance_update +=
        std::chrono::duration<double>(std::chrono::steady_clock::now() - guidance_start).count();
  }
  if (!master.solved || !master.decoded_valid) {
    stats.total_master_lp_time_sec += master.lp_solve_time_sec;
    stats.total_master_mip_time_sec += master.mip_solve_time_sec;
    stats.time_master_incremental += master.incremental_time_sec;
    stats.time_master_model_io += master.lp_model_write_time_sec + master.mip_model_write_time_sec +
                                  master.mip_warm_start_write_time_sec;
    stats.time_master_parse += master.lp_parse_time_sec + master.mip_parse_time_sec;
    return aplicado;
  }

  aplicado.valid_solution_found = true;
  stats.master_produced_valid_solution += 1;

  stats.total_master_lp_time_sec += master.lp_solve_time_sec;
  stats.total_master_mip_time_sec += master.mip_solve_time_sec;
  stats.time_master_incremental += master.incremental_time_sec;
  stats.time_master_model_io += master.lp_model_write_time_sec + master.mip_model_write_time_sec +
                                master.mip_warm_start_write_time_sec;
  stats.time_master_parse += master.lp_parse_time_sec + master.mip_parse_time_sec;
  stats.time_master_decode += master.decode_time_sec;
  stats.time_validation += master.validation_time_sec;
  if (!snapshot.columnas.empty()) {
    stats.last_active_column_rate = static_cast<double>(master.selected_indices.size()) /
                                    static_cast<double>(snapshot.columnas.size());
  }

  const auto objective_start = std::chrono::steady_clock::now();
  const double costo_master = master.estado_decodificado.objective();
  stats.time_master_objective +=
      std::chrono::duration<double>(std::chrono::steady_clock::now() - objective_start).count();
  aplicado.decoded_cost = costo_master;
  aplicado.cost_after_local_search = costo_master;
  if (costo_master + 1e-9 < mejor_costo) {
    const auto copy_start = std::chrono::steady_clock::now();
    mejor_estado = master.estado_decodificado.copy();
    stats.time_state_copy +=
        std::chrono::duration<double>(std::chrono::steady_clock::now() - copy_start).count();
    mejor_costo = costo_master;
    historial.push_back({iteracion, mejor_costo});
    aplicado.mejoro_global = true;
    stats.master_improved_global += 1;
    stats.best_solution_origin = final_pass ? "master_final" : "master_iter";
  }
  if (!final_pass && costo_master + 1e-9 < costo_actual) {
    aplicado.mejoro_actual = true;
    stats.master_improved_current += 1;
  }
  if (!final_pass && cfg.use_reinjection && costo_master + 1e-9 < costo_actual) {
    const auto copy_start = std::chrono::steady_clock::now();
    estado_actual = master.estado_decodificado.copy();
    stats.time_state_copy +=
        std::chrono::duration<double>(std::chrono::steady_clock::now() - copy_start).count();
    costo_actual = costo_master;
    aplicado.reinjected = true;
    stats.reinjections_applied += 1;
    if (sa != nullptr && cfg.use_reheat) {
      sa->reheatar(cfg.reheat_factor);
      aplicado.reheated = true;
      stats.reheats_applied += 1;
    }
  }
  aplicado.incumbent_after = mejor_costo;
  aplicado.temperature_after = sa != nullptr ? sa->temperatura() : aplicado.temperature_before;
  return aplicado;
}

ResultadoAlgoritmo ejecutar_con_reinyeccion(const EstadoLRP &sol_inicial,
                                            const std::vector<OperadorFn> &destroyers,
                                            const std::vector<OperadorFn> &repairers,
                                            const ConfigALNSSPL &cfg,
                                            ALNSSPLRunStats &stats) {
  if (destroyers.empty() || repairers.empty()) {
    throw std::invalid_argument("Se necesita al menos 1 destroy y 1 repair");
  }

  std::mt19937 rng(cfg.config_alns.semilla);
  const auto t0 = std::chrono::steady_clock::now();
  GuidanceState guidance;
  std::vector<OperadorFn> destroyers_local = destroyers;
  std::vector<OperadorFn> repairers_local = repairers;
  std::vector<std::string> destroyer_names_local = {
      "random_removal", "worst_removal", "shaw_removal", "route_removal", "depot_closing"};
  std::optional<int> idx_dual_guided;
  std::optional<int> idx_dual_depot;
  std::optional<int> idx_dual_composite;
  std::optional<int> idx_reduced_cost;
  std::optional<int> idx_reduced_cost_weighted;
  int no_mejora_pre_iter = 0;
  if (usa_dual_guided_repair(cfg)) {
    if (!repairers_local.empty()) {
      repairers_local[0] = [&](EstadoLRP estado, std::mt19937 &op_rng) {
        return dual_guided_greedy_repair(std::move(estado), op_rng, guidance, cfg, stats);
      };
    }
    if (repairers_local.size() > 1) {
      repairers_local[1] = [&](EstadoLRP estado, std::mt19937 &op_rng) {
        return dual_guided_regret2_repair(std::move(estado), op_rng, guidance, cfg, stats);
      };
    }
  }
  if (usa_dual_guided_customer(cfg)) {
    idx_dual_guided = static_cast<int>(destroyers_local.size());
    destroyers_local.push_back([&](EstadoLRP estado, std::mt19937 &op_rng) {
      if (cfg.use_stabilized_customer_dual) {
        const int n_clients = estado.datos ? estado.datos->num_clientes : 0;
        if (!compute_customer_gate(guidance, cfg, stats, n_clients)) {
          return random_removal(std::move(estado), op_rng);
        }
      }
      return dual_guided_customer_removal(std::move(estado), op_rng, guidance, stats);
    });
    destroyer_names_local.push_back("dual_guided_customer");
    stats.dual_guided_operator_weight = 1.0;
  }
  if (usa_dual_guided_depot(cfg)) {
    idx_dual_depot = static_cast<int>(destroyers_local.size());
    destroyers_local.push_back([&](EstadoLRP estado, std::mt19937 &op_rng) {
      bool gate_open = false;
      if (cfg.force_gate_open) {
        gate_open = true;
      } else {
        const int umbral = cfg.depot_dual_activation_stagnation > 0
                               ? cfg.depot_dual_activation_stagnation
                               : std::max(1, cfg.master_estancamiento_iter);
        gate_open = no_mejora_pre_iter >= umbral;
      }
      if (!gate_open && cfg.use_depot_dual_context_gate) {
        ++stats.dual_depot_gated_skips;
        return depot_closing(std::move(estado), op_rng);
      }
      if (cfg.use_depot_dual_temporal_gate) {
        if (!compute_depot_gate(guidance, cfg, stats)) {
          return depot_closing(std::move(estado), op_rng);
        }
      }
      return dual_guided_depot_closing(std::move(estado), op_rng, guidance, cfg, gate_open, stats);
    });
    destroyer_names_local.push_back("dual_guided_depot");
    stats.dual_depot_operator_weight = 1.0;
  }
  if (usa_dual_guided_composite(cfg)) {
    idx_dual_composite = static_cast<int>(destroyers_local.size());
    destroyers_local.push_back([&](EstadoLRP estado, std::mt19937 &op_rng) {
      return dual_guided_composite_removal(std::move(estado), op_rng, guidance, cfg, stats);
    });
    destroyer_names_local.push_back("dual_guided_composite");
    stats.composite_operator_weight = 1.0;
  }
  if (usa_reduced_cost_guided_removal(cfg)) {
    idx_reduced_cost = static_cast<int>(destroyers_local.size());
    destroyers_local.push_back([&](EstadoLRP estado, std::mt19937 &op_rng) {
      return reduced_cost_removal(std::move(estado), op_rng, guidance, stats);
    });
    destroyer_names_local.push_back("reduced_cost_removal");
    stats.reduced_cost_operator_weight = 1.0;
  }
  if (usa_reduced_cost_guided_removal_weighted(cfg)) {
    idx_reduced_cost_weighted = static_cast<int>(destroyers_local.size());
    destroyers_local.push_back([&](EstadoLRP estado, std::mt19937 &op_rng) {
      return reduced_cost_removal_weighted(std::move(estado), op_rng, guidance, stats);
    });
    destroyer_names_local.push_back("reduced_cost_removal_weighted");
    stats.reduced_cost_operator_weight = 1.0;
  }

  RouletteWheel ruleta_d(static_cast<int>(destroyers_local.size()));
  RouletteWheel ruleta_r(static_cast<int>(repairers_local.size()));
  ReheatableSA sa(cfg.config_alns.temperatura_inicial, cfg.config_alns.temperatura_final,
                  cfg.config_alns.factor_enfriamiento);
  int next_pool_state_id = 1;

  RoutePool pool;
  {
    const auto pool_insert_start = std::chrono::steady_clock::now();
    const PoolStateMetadata meta = make_pool_metadata(next_pool_state_id++, "initial");
    pool.insertar_desde_estado(sol_inicial, &meta);
    stats.time_pool_insert += std::chrono::duration<double>(
                                  std::chrono::steady_clock::now() - pool_insert_start)
                                  .count();
  }

  EstadoLRP estado_actual = sol_inicial.copy();
  EstadoLRP mejor_estado = estado_actual.copy();
  double costo_actual = estado_actual.objective();
  double mejor_costo = costo_actual;
  int sin_mejora_global = 0;
  int master_call_id = 0;
  std::vector<PendingReheatEval> pending_reheats;
  double reheat_effect_sum = 0.0;
  int accepted_moves = 0;
  std::size_t next_checkpoint = 0;
  SegmentStats seg_stats;

  ResultadoAlgoritmo resultado{mejor_estado, costo_actual, mejor_costo,
                               cfg.config_alns.max_iteraciones, {{0, mejor_costo}}, {}, {}, {}};
  resultado.eventos.push_back(basic_event(0, 0.0, costo_actual, mejor_costo, "checkpoint", "",
                                          "", true, sa.temperatura(),
                                          static_cast<int>(pool.size())));

  for (int iter = 1; iter <= cfg.config_alns.max_iteraciones; ++iter) {
    if (stop_by_time(cfg, elapsed_since(t0))) {
      resultado.iteraciones = iter - 1;
      break;
    }
    for (auto it = pending_reheats.begin(); it != pending_reheats.end();) {
      if (iter < it->target_iteration) {
        ++it;
        continue;
      }
      if (it->event_index < resultado.eventos.size()) {
        auto &ev = resultado.eventos[it->event_index];
        ev.best_cost_after_window = mejor_costo;
        ev.delta_post_ls_pct = relative_improvement_pct(it->best_cost_before, mejor_costo);
        reheat_effect_sum += ev.delta_post_ls_pct;
        if (mejor_costo >= it->best_cost_before - 1e-9) {
          stats.reheats_without_improvement += 1;
        }
      }
      it = pending_reheats.erase(it);
    }
    no_mejora_pre_iter = sin_mejora_global;
    int id_d = ruleta_d.seleccionar(rng);
    int id_r = ruleta_r.seleccionar(rng);
    const std::string op_destroy = id_d >= 0 && id_d < static_cast<int>(destroyer_names_local.size())
                                       ? destroyer_names_local[id_d]
                                       : "destroy_" + std::to_string(id_d);
    const std::string op_repair = repairer_name(id_r);
    const std::string selected_destroy = op_destroy;
    std::string executed_destroy = op_destroy;
    const int iterations_since_best_pre = sin_mejora_global;
    const double seconds_since_best_pre = 0.0;
    const bool context_gate_applicable =
        cfg.use_depot_dual_context_gate && idx_dual_depot.has_value() && id_d == *idx_dual_depot;
    bool context_gate_passed = true;
    std::string context_gate_failure_reason;

    const double objective_before_destroy = costo_actual;
    const auto destroy_start = std::chrono::steady_clock::now();
    EstadoLRP s_nuevo = destroyers_local[id_d](estado_actual.copy(), rng);
    stats.time_destroy +=
        std::chrono::duration<double>(std::chrono::steady_clock::now() - destroy_start).count();
    const auto repair_start = std::chrono::steady_clock::now();
    s_nuevo = repairers_local[id_r](std::move(s_nuevo), rng);
    stats.time_repair +=
        std::chrono::duration<double>(std::chrono::steady_clock::now() - repair_start).count();
    double f_nuevo = s_nuevo.objective();
    const double objective_after_repair = f_nuevo;
    const double gain_after_repair_pct =
        relative_improvement_pct(objective_before_destroy, objective_after_repair);
    const bool improved_current_after_repair =
        objective_after_repair < objective_before_destroy - 1e-9;
    const bool dual_guided_selected =
        (idx_dual_guided.has_value() && id_d == *idx_dual_guided) ||
        (idx_dual_depot.has_value() && id_d == *idx_dual_depot) ||
        (idx_dual_composite.has_value() && id_d == *idx_dual_composite) ||
        (idx_reduced_cost.has_value() && id_d == *idx_reduced_cost) ||
        (idx_reduced_cost_weighted.has_value() && id_d == *idx_reduced_cost_weighted);
    if (context_gate_applicable) {
      const int umbral = cfg.depot_dual_activation_stagnation > 0
                             ? cfg.depot_dual_activation_stagnation
                             : std::max(1, cfg.master_estancamiento_iter);
      context_gate_passed = cfg.force_gate_open || iterations_since_best_pre >= umbral;
      if (!context_gate_passed) {
        executed_destroy = "depot_closing";
        context_gate_failure_reason = "NOT_STAGNATED";
      }
    }

    // Shadow gate signal computation (A3C-S / A3D-S pilot instrumentation)
    GateSignals gate_sig;
    if (cfg.use_shadow_gate_logging && guidance.duales_disponibles) {
      const bool is_cust = idx_dual_guided.has_value() && id_d == *idx_dual_guided;
      const bool is_dep  = idx_dual_depot.has_value()  && id_d == *idx_dual_depot;
      if (is_cust || is_dep) {
        gate_sig.applicable = true;
        if (is_cust) {
          const int n_c = estado_actual.datos->num_clientes;
          const int lim = std::min(n_c + 1, static_cast<int>(guidance.smoothed_customer_duals.size()));
          int positive = 0;
          for (int i = 1; i < lim; ++i)
            if (guidance.smoothed_customer_duals[i] > 0.0) ++positive;
          gate_sig.density = (n_c > 0) ? static_cast<double>(positive) / n_c : 0.0;
          if (!guidance.prev_smoothed_customer_duals.empty()) {
            const int plim = std::min(n_c + 1, static_cast<int>(guidance.prev_smoothed_customer_duals.size()));
            std::vector<double> cur(guidance.smoothed_customer_duals.begin() + 1,
                                    guidance.smoothed_customer_duals.begin() + lim);
            std::vector<double> prv(guidance.prev_smoothed_customer_duals.begin() + 1,
                                    guidance.prev_smoothed_customer_duals.begin() + plim);
            if (prv.size() < cur.size()) prv.resize(cur.size(), 0.0);
            gate_sig.jaccard = jaccard_topk(cur, prv, 0.20);
          }
          const bool d_ok = gate_sig.density >= cfg.stabilized_customer_density_threshold;
          const bool j_ok = cfg.stabilized_customer_jaccard_threshold <= 0.0 ||
                            (gate_sig.jaccard >= 0.0 && gate_sig.jaccard >= cfg.stabilized_customer_jaccard_threshold);
          gate_sig.passed = d_ok && j_ok;
          if (!gate_sig.passed) {
            if (!d_ok && !j_ok) gate_sig.failure_reason = "density+jaccard";
            else if (!d_ok)     gate_sig.failure_reason = "density";
            else                gate_sig.failure_reason = "jaccard";
          }
        } else {
          if (!guidance.prev_smoothed_depot_duals.empty()) {
            gate_sig.cosine = cosine_similarity(guidance.smoothed_depot_duals,
                                                guidance.prev_smoothed_depot_duals);
            gate_sig.passed = cfg.stabilized_depot_cosine_threshold <= 0.0 ||
                              gate_sig.cosine >= cfg.stabilized_depot_cosine_threshold;
            if (!gate_sig.passed) gate_sig.failure_reason = "cosine";
          } else {
            gate_sig.passed = true; // first call bypass
          }
        }
      }
    }

    double sigma = cfg.config_alns.sigma4;
    bool mejora_global_iter = false;
    bool accepted = false;

    if (f_nuevo < mejor_costo) {
      mejor_estado = s_nuevo.copy();
      mejor_costo = f_nuevo;
      estado_actual = std::move(s_nuevo);
      costo_actual = mejor_costo;
      sigma = cfg.config_alns.sigma1;
      accepted = true;
      accepted_moves += 1;
      resultado.historial_mejoras.push_back({iter, mejor_costo});
      TraceEvent ev = basic_event(iter, elapsed_since(t0), costo_actual, mejor_costo,
                                  "new_incumbent", op_destroy, op_repair, true,
                                  sa.temperatura(), static_cast<int>(pool.size()));
      attach_iteration_metrics(ev, dual_guided_selected, selected_destroy, executed_destroy,
                               objective_before_destroy, objective_after_repair,
                               gain_after_repair_pct, iterations_since_best_pre,
                               seconds_since_best_pre);
      attach_gate_signals(ev, gate_sig);
      attach_context_gate_signals(ev, context_gate_applicable, context_gate_passed,
                                  context_gate_failure_reason);
      resultado.eventos.push_back(ev);
      {
        const auto pool_insert_start = std::chrono::steady_clock::now();
        const PoolStateMetadata meta = make_pool_metadata(next_pool_state_id++, "alns_best");
        pool.insertar_desde_estado(mejor_estado, &meta);
        stats.time_pool_insert += std::chrono::duration<double>(
                                      std::chrono::steady_clock::now() - pool_insert_start)
                                      .count();
      }
      mejora_global_iter = true;
      stats.best_solution_origin = "alns";
    } else if (f_nuevo < costo_actual) {
      estado_actual = std::move(s_nuevo);
      costo_actual = f_nuevo;
      sigma = cfg.config_alns.sigma2;
      accepted = true;
      accepted_moves += 1;
      {
        const auto pool_insert_start = std::chrono::steady_clock::now();
        const PoolStateMetadata meta = make_pool_metadata(next_pool_state_id++, "alns_current");
        pool.insertar_desde_estado(estado_actual, &meta);
        stats.time_pool_insert += std::chrono::duration<double>(
                                      std::chrono::steady_clock::now() - pool_insert_start)
                                      .count();
      }
    } else {
      const auto acceptance_start = std::chrono::steady_clock::now();
      const bool accepted_sa = sa.aceptar(f_nuevo, costo_actual, rng);
      stats.time_acceptance += std::chrono::duration<double>(
                                   std::chrono::steady_clock::now() - acceptance_start)
                                   .count();
      if (accepted_sa) {
      estado_actual = std::move(s_nuevo);
      costo_actual = f_nuevo;
      sigma = cfg.config_alns.sigma3;
      accepted = true;
      accepted_moves += 1;
      {
        const auto pool_insert_start = std::chrono::steady_clock::now();
        const PoolStateMetadata meta = make_pool_metadata(next_pool_state_id++, "alns_sa");
        pool.insertar_desde_estado(estado_actual, &meta);
        stats.time_pool_insert += std::chrono::duration<double>(
                                      std::chrono::steady_clock::now() - pool_insert_start)
                                      .count();
      }
      }
    }

    ruleta_d.registrar(id_d, sigma);
    ruleta_r.registrar(id_r, sigma);
    if (idx_dual_guided.has_value() && id_d == *idx_dual_guided) {
      stats.dual_guided_operator_usos += 1;
    }
    if (idx_dual_depot.has_value() && id_d == *idx_dual_depot) {
      stats.dual_depot_operator_usos += 1;
    }
    if (idx_dual_composite.has_value() && id_d == *idx_dual_composite) {
      stats.composite_operator_usos += 1;
      if (improved_current_after_repair) {
        stats.composite_improving_calls += 1;
        stats.composite_gain_sum += gain_after_repair_pct;
      }
    }
    if (idx_reduced_cost.has_value() && id_d == *idx_reduced_cost) {
      stats.reduced_cost_operator_usos += 1;
      if (improved_current_after_repair) {
        stats.reduced_cost_improving_calls += 1;
        stats.reduced_cost_gain_sum += gain_after_repair_pct;
      }
    }
    if (idx_reduced_cost_weighted.has_value() && id_d == *idx_reduced_cost_weighted) {
      stats.reduced_cost_operator_usos += 1;
      if (improved_current_after_repair) {
        stats.reduced_cost_improving_calls += 1;
        stats.reduced_cost_gain_sum += gain_after_repair_pct;
      }
    }

    // Track segment-level dual-guided vs conventional operator comparison
    {
      if (dual_guided_selected) {
        seg_stats.dual_guided_calls += 1;
        if (improved_current_after_repair) {
          seg_stats.dual_guided_improvements += 1;
          seg_stats.dual_guided_gain_sum += gain_after_repair_pct;
        }
      } else {
        seg_stats.conventional_calls += 1;
        if (improved_current_after_repair) {
          seg_stats.conventional_improvements += 1;
          seg_stats.conventional_gain_sum += gain_after_repair_pct;
        }
      }
    }

    if (cfg.log_iteration_events) {
      TraceEvent iter_event = basic_event(iter, elapsed_since(t0), costo_actual, mejor_costo,
                                          "iteration", op_destroy, op_repair, accepted,
                                          sa.temperatura(), static_cast<int>(pool.size()));
      attach_iteration_metrics(iter_event, dual_guided_selected, selected_destroy,
                               executed_destroy, objective_before_destroy,
                               objective_after_repair, gain_after_repair_pct,
                               iterations_since_best_pre, seconds_since_best_pre);
      attach_gate_signals(iter_event, gate_sig);
      attach_context_gate_signals(iter_event, context_gate_applicable, context_gate_passed,
                                  context_gate_failure_reason);
      resultado.eventos.push_back(iter_event);
    }

    sa.enfriar();

    if (iter % cfg.config_alns.segmento == 0) {
      ruleta_d.actualizar_pesos(cfg.config_alns.factor_reaccion);
      ruleta_r.actualizar_pesos(cfg.config_alns.factor_reaccion);
      TraceEvent ab_event = basic_event(iter, elapsed_since(t0), costo_actual, mejor_costo,
                                        "adaptation_block", op_destroy, op_repair, accepted,
                                        sa.temperatura(), static_cast<int>(pool.size()));
      attach_iteration_metrics(ab_event, dual_guided_selected, selected_destroy,
                               executed_destroy, objective_before_destroy,
                               objective_after_repair, gain_after_repair_pct,
                               iterations_since_best_pre, seconds_since_best_pre);
      attach_gate_signals(ab_event, gate_sig);
      attach_context_gate_signals(ab_event, context_gate_applicable, context_gate_passed,
                                  context_gate_failure_reason);
      ab_event.seg_dual_guided_calls = seg_stats.dual_guided_calls;
      ab_event.seg_dual_guided_improvements = seg_stats.dual_guided_improvements;
      ab_event.seg_dual_guided_mean_gain = seg_stats.dual_guided_calls > 0
          ? seg_stats.dual_guided_gain_sum / seg_stats.dual_guided_calls : 0.0;
      ab_event.seg_conventional_calls = seg_stats.conventional_calls;
      ab_event.seg_conventional_improvements = seg_stats.conventional_improvements;
      ab_event.seg_conventional_mean_gain = seg_stats.conventional_calls > 0
          ? seg_stats.conventional_gain_sum / seg_stats.conventional_calls : 0.0;
      resultado.eventos.push_back(ab_event);
      seg_stats.reset();
    }

    while (next_checkpoint < cfg.config_alns.checkpoint_seconds.size() &&
           elapsed_since(t0) >= cfg.config_alns.checkpoint_seconds[next_checkpoint]) {
      TraceEvent checkpoint = basic_event(iter, elapsed_since(t0), costo_actual, mejor_costo,
                                          "checkpoint", "", "", accepted, sa.temperatura(),
                                          static_cast<int>(pool.size()));
      checkpoint.master_calls = stats.master_iterative_calls + stats.master_final_calls;
      checkpoint.reheats = stats.reheats_applied;
      checkpoint.accepted_moves = accepted_moves;
      attach_iteration_metrics(checkpoint, dual_guided_selected, selected_destroy,
                               executed_destroy, objective_before_destroy,
                               objective_after_repair, gain_after_repair_pct,
                               iterations_since_best_pre, seconds_since_best_pre);
      attach_gate_signals(checkpoint, gate_sig);
      attach_context_gate_signals(checkpoint, context_gate_applicable, context_gate_passed,
                                  context_gate_failure_reason);
      resultado.eventos.push_back(checkpoint);
      ++next_checkpoint;
    }

    sin_mejora_global = mejora_global_iter ? 0 : sin_mejora_global + 1;

    if (cfg.config_alns.max_iter_sin_mejora > 0 &&
        sin_mejora_global >= cfg.config_alns.max_iter_sin_mejora) {
      resultado.iteraciones = iter;
      break;
    }

    if (usa_master_durante_busqueda(cfg)) {
      const bool trigger_periodico = cfg.master_periodo_iter > 0 && iter % cfg.master_periodo_iter == 0;
      const bool trigger_estancamiento = cfg.master_estancamiento_iter > 0 &&
                                         sin_mejora_global >= cfg.master_estancamiento_iter;
      if (trigger_periodico || trigger_estancamiento) {
        stats.master_iterative_calls += 1;
        if (trigger_periodico) {
          stats.master_calls_by_period += 1;
        }
        if (trigger_estancamiento) {
          stats.master_calls_by_stagnation += 1;
        }
        ++master_call_id;
        const std::string master_call_reason = trigger_periodico && trigger_estancamiento
                                                   ? "periodic+stagnation"
                                                   : (trigger_periodico ? "periodic" : "stagnation");
        const double remaining_time_sec =
            cfg.config_alns.time_limit_sec > 0.0
                ? std::max(0.0, cfg.config_alns.time_limit_sec - elapsed_since(t0))
                : cfg.config_master.highs_time_limit_seg;
        MasterApplyResult aplicado = aplicar_master(cfg, pool, iter, false, estado_actual,
                                                    costo_actual, mejor_estado, mejor_costo,
                                                    resultado.historial_mejoras, &sa, stats,
                                                    &guidance, remaining_time_sec,
                                                    master_call_reason);
        resultado.master_calls.push_back(build_master_call_detail(
            aplicado.master_result, aplicado.snapshot_used, pool, master_call_id, iter,
            elapsed_since(t0), false, master_call_reason));
        TraceEvent lp_event;
        lp_event.iteration = iter;
        lp_event.master_call_id = master_call_id;
        lp_event.elapsed_sec = elapsed_since(t0);
        lp_event.current_cost = costo_actual;
        lp_event.best_cost = mejor_costo;
        lp_event.event_type = "master_lp";
        lp_event.temperature = sa.temperatura();
        lp_event.pool_size = static_cast<int>(pool.size());
        lp_event.cost_before_master = aplicado.cost_before_master;
        lp_event.lp_objective = aplicado.master_result.lp_objective;
        lp_event.mip_objective = aplicado.master_result.mip_objective;
        lp_event.decoded_cost = aplicado.decoded_cost;
        lp_event.cost_after_local_search = aplicado.cost_after_local_search;
        lp_event.incumbent_before = aplicado.incumbent_before;
        lp_event.incumbent_after = aplicado.incumbent_after;
        lp_event.reinjected = aplicado.reinjected;
        lp_event.accepted_as_current = aplicado.reinjected;
        lp_event.became_global_best = aplicado.mejoro_global;
        lp_event.delta_master_pct = relative_improvement_pct(aplicado.cost_before_master, aplicado.decoded_cost);
        lp_event.delta_post_ls_pct = relative_improvement_pct(aplicado.cost_before_master, aplicado.cost_after_local_search);
        lp_event.delta_inc_pct = relative_improvement_pct(aplicado.incumbent_before, aplicado.incumbent_after);
        lp_event.master_type = "LP";
        lp_event.master_status = aplicado.master_result.lp_status;
        lp_event.master_runtime = aplicado.master_result.lp_solve_time_sec;
        lp_event.master_objective = aplicado.master_result.lp_objective;
        lp_event.master_bound = aplicado.master_result.lp_objective;
        lp_event.master_gap = 0.0;
        lp_event.master_wall_time = aplicado.master_result.lp_solve_time_sec;
        lp_event.master_time_budget = remaining_time_sec;
        lp_event.num_columns = aplicado.master_result.num_columns;
        lp_event.num_active_columns = aplicado.master_result.num_active_columns;
        lp_event.num_open_depots = aplicado.master_result.num_open_depots;
        lp_event.time_master_build = aplicado.master_result.build_time_sec;
        lp_event.time_master_incremental = aplicado.master_result.incremental_time_sec;
        lp_event.time_master_model_io = aplicado.master_result.lp_model_write_time_sec;
        lp_event.time_master_parse = aplicado.master_result.lp_parse_time_sec;
        lp_event.time_master_decode = aplicado.master_result.decode_time_sec;
        lp_event.time_validation = aplicado.master_result.validation_time_sec;
        lp_event.time_master_guidance_update = stats.time_master_guidance_update;
        lp_event.time_master_objective = stats.time_master_objective;
        lp_event.time_state_copy = stats.time_state_copy;
        lp_event.time_event_logging = stats.time_event_logging;
        lp_event.dual_customer_mean = aplicado.master_result.dual_customer_mean;
        lp_event.dual_customer_max = aplicado.master_result.dual_customer_max;
        lp_event.dual_customer_std = aplicado.master_result.dual_customer_std;
        lp_event.dual_customer_min = aplicado.master_result.dual_customer_min;
        lp_event.dual_customer_l1 = aplicado.master_result.dual_customer_l1;
        lp_event.dual_customer_l2 = aplicado.master_result.dual_customer_l2;
        lp_event.dual_customer_nonzero_pct = aplicado.master_result.dual_customer_nonzero_pct;
        lp_event.dual_customer_entropy = aplicado.master_result.dual_customer_entropy;
        lp_event.dual_customer_top10_mass = aplicado.master_result.dual_customer_top10_mass;
        lp_event.dual_customer_top20_mass = aplicado.master_result.dual_customer_top20_mass;
        lp_event.dual_depot_mean = aplicado.master_result.dual_depot_mean;
        lp_event.dual_depot_max = aplicado.master_result.dual_depot_max;
        lp_event.dual_depot_std = aplicado.master_result.dual_depot_std;
        lp_event.dual_depot_min = aplicado.master_result.dual_depot_min;
        lp_event.dual_depot_l1 = aplicado.master_result.dual_depot_l1;
        lp_event.dual_depot_l2 = aplicado.master_result.dual_depot_l2;
        lp_event.dual_depot_nonzero_pct = aplicado.master_result.dual_depot_nonzero_pct;
        lp_event.dual_depot_entropy = aplicado.master_result.dual_depot_entropy;
        lp_event.dual_depot_top1_mass = aplicado.master_result.dual_depot_top1_mass;
        lp_event.dual_depot_top2_mass = aplicado.master_result.dual_depot_top2_mass;
        lp_event.num_positive_duals = aplicado.master_result.num_positive_duals;
        lp_event.lp_optimal = aplicado.master_result.lp_duals_valid;
        lp_event.dual_customer_spearman_prev = aplicado.master_result.dual_customer_spearman_prev;
        lp_event.dual_customer_cosine_prev = aplicado.master_result.dual_customer_cosine_prev;
        lp_event.dual_customer_top10_jaccard_prev = aplicado.master_result.dual_customer_top10_jaccard_prev;
        lp_event.dual_customer_top20_jaccard_prev = aplicado.master_result.dual_customer_top20_jaccard_prev;
        lp_event.dual_depot_spearman_prev = aplicado.master_result.dual_depot_spearman_prev;
        lp_event.dual_depot_cosine_prev = aplicado.master_result.dual_depot_cosine_prev;
        lp_event.termination_reason = aplicado.master_result.termination_reason;
        lp_event.master_call_reason = master_call_reason;
        resultado.eventos.push_back(lp_event);

        TraceEvent mip_event = lp_event;
        mip_event.event_type = "master_mip";
        mip_event.master_type = "MIP";
        mip_event.master_status = aplicado.master_result.mip_status;
        mip_event.master_runtime = aplicado.master_result.mip_solve_time_sec;
        mip_event.master_objective = aplicado.master_result.mip_objective;
        mip_event.master_bound = aplicado.master_result.mip_bound;
        mip_event.master_gap = aplicado.master_result.mip_gap;
        mip_event.master_wall_time = aplicado.master_result.mip_solve_time_sec;
        mip_event.mip_incumbent = aplicado.master_result.mip_objective;
        mip_event.mip_bound = aplicado.master_result.mip_bound;
        mip_event.mip_gap = aplicado.master_result.mip_gap;
        mip_event.time_master_model_io = aplicado.master_result.mip_model_write_time_sec +
                                         aplicado.master_result.mip_warm_start_write_time_sec;
        mip_event.time_master_parse = aplicado.master_result.mip_parse_time_sec;
        resultado.eventos.push_back(mip_event);
        if (aplicado.duales_actualizados) {
          resultado.eventos.push_back(basic_event(iter, elapsed_since(t0), costo_actual, mejor_costo,
                                                  "dual_update", "", "", false,
                                                  sa.temperatura(), static_cast<int>(pool.size())));
        }
        if (aplicado.reinjected) {
          resultado.eventos.push_back(basic_event(iter, elapsed_since(t0), costo_actual, mejor_costo,
                                                  "reinjection", "", "", true,
                                                  sa.temperatura(), static_cast<int>(pool.size())));
          if (aplicado.reheated) {
            TraceEvent reheat_event = basic_event(iter, elapsed_since(t0), costo_actual, mejor_costo,
                                                  "reheat", "", "", true,
                                                  sa.temperatura(), static_cast<int>(pool.size()));
            reheat_event.temperature_before = aplicado.temperature_before;
            reheat_event.temperature_after = aplicado.temperature_after;
            reheat_event.best_cost_before = aplicado.incumbent_before;
            reheat_event.best_cost_after_window = aplicado.incumbent_before;
            reheat_event.evaluation_window = cfg.reheat_evaluation_window;
            resultado.eventos.push_back(reheat_event);
            pending_reheats.push_back({resultado.eventos.size() - 1, iter,
                                       iter + std::max(1, cfg.reheat_evaluation_window),
                                       aplicado.incumbent_before});
          }
        }
        if (aplicado.mejoro_global) {
          resultado.eventos.push_back(basic_event(iter, elapsed_since(t0), costo_actual, mejor_costo,
                                                  "new_incumbent", "", "", true,
                                                  sa.temperatura(), static_cast<int>(pool.size())));
        }
        if (aplicado.valid_solution_found || aplicado.mejoro_global) {
          {
            const auto pool_insert_start = std::chrono::steady_clock::now();
            const PoolStateMetadata current_meta = make_pool_metadata(next_pool_state_id++, "master_iter_current");
            pool.insertar_desde_estado(estado_actual, &current_meta);
            const PoolStateMetadata best_meta = make_pool_metadata(next_pool_state_id++, "master_iter_best");
            pool.insertar_desde_estado(mejor_estado, &best_meta);
            stats.time_pool_insert += std::chrono::duration<double>(
                                          std::chrono::steady_clock::now() - pool_insert_start)
                                          .count();
          }
          const int prev_prunings = stats.pool_prunings;
          podar_pool_si_hace_falta(pool, cfg, mejor_estado, guidance, stats);
          if (stats.pool_prunings > prev_prunings) {
            resultado.eventos.push_back(basic_event(iter, elapsed_since(t0), costo_actual, mejor_costo,
                                                    "pool_prune", "", "", true,
                                                    sa.temperatura(), static_cast<int>(pool.size())));
          }
        }
        sin_mejora_global = 0;
      }
    }
    resultado.iteraciones = iter;
  }

  for (auto &pending : pending_reheats) {
    if (pending.event_index < resultado.eventos.size()) {
      auto &ev = resultado.eventos[pending.event_index];
      ev.best_cost_after_window = mejor_costo;
      ev.delta_post_ls_pct = relative_improvement_pct(pending.best_cost_before, mejor_costo);
      reheat_effect_sum += ev.delta_post_ls_pct;
      if (mejor_costo >= pending.best_cost_before - 1e-9) {
        stats.reheats_without_improvement += 1;
      }
    }
  }
  if (stats.num_reheats > 0) {
    stats.reheat_effect_mean_pct = reheat_effect_sum / static_cast<double>(stats.num_reheats);
  }
  if (resultado.iteraciones == 0) {
    resultado.iteraciones = cfg.config_alns.max_iteraciones;
  }

  resultado.mejor_estado = mejor_estado.copy();
  resultado.costo_final = mejor_costo;

  if (usa_master_final(cfg)) {
    ++master_call_id;
    const std::string master_call_reason = "final";
    const double remaining_time_sec =
        cfg.config_alns.time_limit_sec > 0.0
            ? std::max(0.0, cfg.config_alns.time_limit_sec - elapsed_since(t0))
            : cfg.config_master.highs_time_limit_seg * cfg.final_master_time_limit_multiplier;
    MasterApplyResult aplicado = aplicar_master(cfg, pool, cfg.config_alns.max_iteraciones, true,
                                                estado_actual, costo_actual, resultado.mejor_estado,
                                                resultado.costo_final, resultado.historial_mejoras,
                                                nullptr, stats, &guidance, remaining_time_sec,
                                                master_call_reason);
    resultado.master_calls.push_back(build_master_call_detail(
        aplicado.master_result, aplicado.snapshot_used, pool, master_call_id,
        cfg.config_alns.max_iteraciones, elapsed_since(t0), true, master_call_reason));
     const bool master_final_valido = aplicado.master_result.solved && aplicado.master_result.decoded_valid;
     if (!master_final_valido) {
       validar_invariantes_run(cfg, stats);
       return resultado;
     }
    TraceEvent lp_event;
    lp_event.iteration = cfg.config_alns.max_iteraciones;
    lp_event.master_call_id = master_call_id;
    lp_event.elapsed_sec = elapsed_since(t0);
    lp_event.current_cost = costo_actual;
    lp_event.best_cost = resultado.costo_final;
    lp_event.event_type = "master_lp";
    lp_event.temperature = sa.temperatura();
    lp_event.pool_size = static_cast<int>(pool.size());
    lp_event.cost_before_master = aplicado.cost_before_master;
    lp_event.lp_objective = aplicado.master_result.lp_objective;
    lp_event.mip_objective = aplicado.master_result.mip_objective;
    lp_event.decoded_cost = aplicado.decoded_cost;
    lp_event.cost_after_local_search = aplicado.cost_after_local_search;
    lp_event.incumbent_before = aplicado.incumbent_before;
    lp_event.incumbent_after = aplicado.incumbent_after;
     lp_event.reinjected = aplicado.reinjected;
     lp_event.accepted_as_current = aplicado.reinjected;
    lp_event.became_global_best = aplicado.mejoro_global;
    lp_event.delta_master_pct = relative_improvement_pct(aplicado.cost_before_master, aplicado.decoded_cost);
    lp_event.delta_post_ls_pct = relative_improvement_pct(aplicado.cost_before_master, aplicado.cost_after_local_search);
    lp_event.delta_inc_pct = relative_improvement_pct(aplicado.incumbent_before, aplicado.incumbent_after);
    lp_event.master_type = "LP";
    lp_event.master_status = aplicado.master_result.lp_status;
    lp_event.master_runtime = aplicado.master_result.lp_solve_time_sec;
    lp_event.master_objective = aplicado.master_result.lp_objective;
    lp_event.master_bound = aplicado.master_result.lp_objective;
    lp_event.master_wall_time = aplicado.master_result.lp_solve_time_sec;
    lp_event.master_time_budget = remaining_time_sec;
    lp_event.num_columns = aplicado.master_result.num_columns;
    lp_event.num_active_columns = aplicado.master_result.num_active_columns;
    lp_event.num_open_depots = aplicado.master_result.num_open_depots;
    lp_event.time_master_build = aplicado.master_result.build_time_sec;
    lp_event.time_master_incremental = aplicado.master_result.incremental_time_sec;
    lp_event.time_master_model_io = aplicado.master_result.lp_model_write_time_sec;
    lp_event.time_master_parse = aplicado.master_result.lp_parse_time_sec;
    lp_event.time_master_decode = aplicado.master_result.decode_time_sec;
    lp_event.time_validation = aplicado.master_result.validation_time_sec;
    lp_event.dual_customer_mean = aplicado.master_result.dual_customer_mean;
    lp_event.dual_customer_max = aplicado.master_result.dual_customer_max;
    lp_event.dual_customer_std = aplicado.master_result.dual_customer_std;
    lp_event.dual_customer_min = aplicado.master_result.dual_customer_min;
    lp_event.dual_customer_l1 = aplicado.master_result.dual_customer_l1;
    lp_event.dual_customer_l2 = aplicado.master_result.dual_customer_l2;
    lp_event.dual_customer_nonzero_pct = aplicado.master_result.dual_customer_nonzero_pct;
    lp_event.dual_customer_entropy = aplicado.master_result.dual_customer_entropy;
    lp_event.dual_customer_top10_mass = aplicado.master_result.dual_customer_top10_mass;
    lp_event.dual_customer_top20_mass = aplicado.master_result.dual_customer_top20_mass;
    lp_event.dual_depot_mean = aplicado.master_result.dual_depot_mean;
    lp_event.dual_depot_max = aplicado.master_result.dual_depot_max;
    lp_event.dual_depot_std = aplicado.master_result.dual_depot_std;
    lp_event.dual_depot_min = aplicado.master_result.dual_depot_min;
    lp_event.dual_depot_l1 = aplicado.master_result.dual_depot_l1;
    lp_event.dual_depot_l2 = aplicado.master_result.dual_depot_l2;
    lp_event.dual_depot_nonzero_pct = aplicado.master_result.dual_depot_nonzero_pct;
    lp_event.dual_depot_entropy = aplicado.master_result.dual_depot_entropy;
    lp_event.dual_depot_top1_mass = aplicado.master_result.dual_depot_top1_mass;
    lp_event.dual_depot_top2_mass = aplicado.master_result.dual_depot_top2_mass;
    lp_event.num_positive_duals = aplicado.master_result.num_positive_duals;
    lp_event.lp_optimal = aplicado.master_result.lp_duals_valid;
    lp_event.dual_customer_spearman_prev = aplicado.master_result.dual_customer_spearman_prev;
    lp_event.dual_customer_cosine_prev = aplicado.master_result.dual_customer_cosine_prev;
    lp_event.dual_customer_top10_jaccard_prev = aplicado.master_result.dual_customer_top10_jaccard_prev;
    lp_event.dual_customer_top20_jaccard_prev = aplicado.master_result.dual_customer_top20_jaccard_prev;
    lp_event.dual_depot_spearman_prev = aplicado.master_result.dual_depot_spearman_prev;
    lp_event.dual_depot_cosine_prev = aplicado.master_result.dual_depot_cosine_prev;
    lp_event.termination_reason = aplicado.master_result.termination_reason;
    lp_event.master_call_reason = master_call_reason;
    resultado.eventos.push_back(lp_event);
    TraceEvent mip_event = lp_event;
    mip_event.event_type = "master_mip";
    mip_event.master_type = "MIP";
    mip_event.master_status = aplicado.master_result.mip_status;
    mip_event.master_runtime = aplicado.master_result.mip_solve_time_sec;
    mip_event.master_objective = aplicado.master_result.mip_objective;
    mip_event.master_bound = aplicado.master_result.mip_bound;
    mip_event.master_gap = aplicado.master_result.mip_gap;
    mip_event.master_wall_time = aplicado.master_result.mip_solve_time_sec;
    mip_event.mip_incumbent = aplicado.master_result.mip_objective;
    mip_event.mip_bound = aplicado.master_result.mip_bound;
    mip_event.mip_gap = aplicado.master_result.mip_gap;
    mip_event.time_master_model_io = aplicado.master_result.mip_model_write_time_sec +
                                     aplicado.master_result.mip_warm_start_write_time_sec;
    mip_event.time_master_parse = aplicado.master_result.mip_parse_time_sec;
    resultado.eventos.push_back(mip_event);
  }

  if (idx_dual_guided.has_value()) {
    stats.dual_guided_operator_weight = ruleta_d.pesos()[*idx_dual_guided];
  }
  if (idx_dual_depot.has_value()) {
    stats.dual_depot_operator_weight = ruleta_d.pesos()[*idx_dual_depot];
  }
  if (idx_dual_composite.has_value()) {
    stats.composite_operator_weight = ruleta_d.pesos()[*idx_dual_composite];
  }
  if (idx_reduced_cost.has_value()) {
    stats.reduced_cost_operator_weight = ruleta_d.pesos()[*idx_reduced_cost];
  } else if (idx_reduced_cost_weighted.has_value()) {
    stats.reduced_cost_operator_weight = ruleta_d.pesos()[*idx_reduced_cost_weighted];
  }

  validar_invariantes_run(cfg, stats);
  if (!ruleta_d.pesos().empty()) {
    if (ruleta_d.pesos().size() > 0) stats.random_removal_weight = ruleta_d.pesos()[0];
    if (ruleta_d.pesos().size() > 1) stats.worst_removal_weight = ruleta_d.pesos()[1];
    if (ruleta_d.pesos().size() > 2) stats.shaw_removal_weight = ruleta_d.pesos()[2];
    if (ruleta_d.pesos().size() > 3) stats.route_removal_weight = ruleta_d.pesos()[3];
    if (ruleta_d.pesos().size() > 4) stats.depot_closing_weight = ruleta_d.pesos()[4];
  }

  return resultado;
}

} // namespace

AlgoritmALNSSPL::AlgoritmALNSSPL(ConfigALNSSPL cfg, std::vector<OperadorFn> destroyers,
                                 std::vector<OperadorFn> repairers)
    : cfg_(std::move(cfg)), destroyers_(std::move(destroyers)),
      repairers_(std::move(repairers)) {}

ResultadoAlgoritmo AlgoritmALNSSPL::ejecutar(const EstadoLRP &sol_inicial) {
  last_run_stats_ = {};
  cfg_ = with_legacy_variant_flags(cfg_);
  cfg_ = with_variant_runtime_defaults(cfg_);

  if (cfg_.require_lp_duals &&
      cfg_.config_master.backend == MasterBackendKind::InternalExact) {
    throw std::runtime_error(
        "require_lp_duals=true pero backend=InternalExact; LP duals requieren HiGHS CLI");
  }

  if (cfg_.variante == VarianteALNSSPL::A0) {
    return ejecutar_alns(sol_inicial, destroyers_, repairers_, cfg_.config_alns);
  }

  if (!usa_master_durante_busqueda(cfg_) && !usa_master_final(cfg_)) {
    return ejecutar_alns(sol_inicial, destroyers_, repairers_, cfg_.config_alns);
  }

  return ejecutar_con_reinyeccion(sol_inicial, destroyers_, repairers_, cfg_, last_run_stats_);
}

std::string AlgoritmALNSSPL::nombre() const {
  return "ALNS-SPL-" + sufijo_variante(cfg_.variante);
}

EstadisticasAlgoritmo AlgoritmALNSSPL::estadisticas() const {
  EstadisticasAlgoritmo out;
  out.metricas["master_iterative_calls"] = last_run_stats_.master_iterative_calls;
  out.metricas["master_final_calls"] = last_run_stats_.master_final_calls;
  out.metricas["master_calls_by_period"] = last_run_stats_.master_calls_by_period;
  out.metricas["master_calls_by_stagnation"] = last_run_stats_.master_calls_by_stagnation;
  out.metricas["master_produced_valid_solution"] = last_run_stats_.master_produced_valid_solution;
  out.metricas["master_improved_current"] = last_run_stats_.master_improved_current;
  out.metricas["master_improved_global"] = last_run_stats_.master_improved_global;
  out.metricas["reinjections_applied"] = last_run_stats_.reinjections_applied;
  out.metricas["reheats_applied"] = last_run_stats_.reheats_applied;
  out.metricas["dual_lp_calls_attempted"] = last_run_stats_.dual_lp_calls_attempted;
  out.metricas["dual_lp_calls_succeeded"] = last_run_stats_.dual_lp_calls_succeeded;
  out.metricas["dual_lp_calls_missing_backend"] = last_run_stats_.dual_lp_calls_missing_backend;
  out.metricas["master_invocations_durante_busqueda"] = last_run_stats_.master_iterative_calls;
  out.metricas["master_invocations_por_periodo"] = last_run_stats_.master_calls_by_period;
  out.metricas["master_invocations_por_estancamiento"] = last_run_stats_.master_calls_by_stagnation;
  out.metricas["master_invocations_total"] =
      last_run_stats_.master_iterative_calls + last_run_stats_.master_final_calls;
  out.metricas["reinyecciones"] = last_run_stats_.reinjections_applied;
  out.metricas["final_master_invocado"] = last_run_stats_.final_master_invocado ? 1.0 : 0.0;
  out.metricas["final_master_time_limit_seg"] = last_run_stats_.final_master_time_limit_seg;
  out.metricas["duales_disponibles"] = last_run_stats_.duales_disponibles ? 1.0 : 0.0;
  out.metricas["dual_guided_fallback_calls"] = last_run_stats_.dual_guided_fallback_calls;
  out.metricas["dual_guided_active_calls"] = last_run_stats_.dual_guided_active_calls;
  out.metricas["dual_guided_operator_usos"] = last_run_stats_.dual_guided_operator_usos;
  out.metricas["random_removal_weight"] = last_run_stats_.random_removal_weight;
  out.metricas["worst_removal_weight"] = last_run_stats_.worst_removal_weight;
  out.metricas["shaw_removal_weight"] = last_run_stats_.shaw_removal_weight;
  out.metricas["route_removal_weight"] = last_run_stats_.route_removal_weight;
  out.metricas["depot_closing_weight"] = last_run_stats_.depot_closing_weight;
  out.metricas["dual_guided_operator_weight"] = last_run_stats_.dual_guided_operator_weight;
  out.metricas["dual_depot_fallback_calls"] = last_run_stats_.dual_depot_fallback_calls;
  out.metricas["dual_depot_active_calls"] = last_run_stats_.dual_depot_active_calls;
  out.metricas["dual_depot_operator_usos"] = last_run_stats_.dual_depot_operator_usos;
  out.metricas["dual_depot_gated_skips"] = last_run_stats_.dual_depot_gated_skips;
  out.metricas["dual_depot_signal_skips"] = last_run_stats_.dual_depot_signal_skips;
  out.metricas["dual_depot_operator_weight"] = last_run_stats_.dual_depot_operator_weight;
  const double opportunities = last_run_stats_.dual_depot_active_calls +
                               last_run_stats_.dual_depot_signal_skips +
                               last_run_stats_.dual_depot_fallback_calls;
  out.metricas["dual_depot_activation_rate"] =
      opportunities > 0.0 ? last_run_stats_.dual_depot_active_calls / opportunities : 0.0;
  out.metricas["dual_depot_skipped_rate"] =
      opportunities > 0.0 ? last_run_stats_.dual_depot_signal_skips / opportunities : 0.0;
  out.metricas["dual_depot_signal_mean"] =
      last_run_stats_.dual_depot_active_calls > 0
          ? last_run_stats_.dual_depot_signal_sum / last_run_stats_.dual_depot_active_calls
          : 0.0;
  out.metricas["composite_fallback_calls"] = last_run_stats_.composite_fallback_calls;
  out.metricas["composite_active_calls"] = last_run_stats_.composite_active_calls;
  out.metricas["composite_operator_usos"] = last_run_stats_.composite_operator_usos;
  out.metricas["composite_operator_weight"] = last_run_stats_.composite_operator_weight;
  out.metricas["composite_improvement_rate"] =
      last_run_stats_.composite_active_calls > 0
          ? static_cast<double>(last_run_stats_.composite_improving_calls) /
                last_run_stats_.composite_active_calls
          : 0.0;
  out.metricas["composite_mean_gain"] =
      last_run_stats_.composite_improving_calls > 0
          ? last_run_stats_.composite_gain_sum / last_run_stats_.composite_improving_calls
          : 0.0;
  out.metricas["reduced_cost_fallback_calls"] = last_run_stats_.reduced_cost_fallback_calls;
  out.metricas["reduced_cost_active_calls"] = last_run_stats_.reduced_cost_active_calls;
  out.metricas["reduced_cost_operator_usos"] = last_run_stats_.reduced_cost_operator_usos;
  out.metricas["reduced_cost_operator_weight"] = last_run_stats_.reduced_cost_operator_weight;
  out.metricas["reduced_cost_fallback_rate"] =
      last_run_stats_.reduced_cost_operator_usos > 0
          ? static_cast<double>(last_run_stats_.reduced_cost_fallback_calls) /
                last_run_stats_.reduced_cost_operator_usos
          : 0.0;
  out.metricas["reduced_cost_improvement_rate"] =
      last_run_stats_.reduced_cost_active_calls > 0
          ? static_cast<double>(last_run_stats_.reduced_cost_improving_calls) /
                last_run_stats_.reduced_cost_active_calls
          : 0.0;
  out.metricas["reduced_cost_mean_gain"] =
      last_run_stats_.reduced_cost_improving_calls > 0
          ? last_run_stats_.reduced_cost_gain_sum / last_run_stats_.reduced_cost_improving_calls
          : 0.0;
  out.metricas["dual_repair_bonus_activation_rate"] =
      last_run_stats_.dual_repair_insertions > 0
          ? static_cast<double>(last_run_stats_.dual_repair_bonus_active) /
                last_run_stats_.dual_repair_insertions
          : 0.0;
  out.metricas["dual_repair_decision_inversion_rate"] =
      last_run_stats_.dual_repair_insertions > 0
          ? static_cast<double>(last_run_stats_.dual_repair_decision_inversions) /
                last_run_stats_.dual_repair_insertions
          : 0.0;
  out.metricas["dual_repair_negative_rc_route_rate"] =
      last_run_stats_.dual_repair_new_routes > 0
          ? static_cast<double>(last_run_stats_.dual_repair_negative_rc_routes) /
                last_run_stats_.dual_repair_new_routes
          : 0.0;
  out.metricas["pool_prunings"] = last_run_stats_.pool_prunings;
  out.metricas["pool_columns_removed"] = last_run_stats_.pool_columns_removed;
  out.metricas["pool_used_dual_pruning"] = last_run_stats_.pool_used_dual_pruning ? 1.0 : 0.0;
  out.metricas["total_master_lp_time_sec"] = last_run_stats_.total_master_lp_time_sec;
  out.metricas["total_master_mip_time_sec"] = last_run_stats_.total_master_mip_time_sec;
  out.metricas["time_destroy"] = last_run_stats_.time_destroy;
  out.metricas["time_repair"] = last_run_stats_.time_repair;
  out.metricas["time_local_search"] = last_run_stats_.time_local_search;
  out.metricas["time_acceptance"] = last_run_stats_.time_acceptance;
  out.metricas["time_pool_insert"] = last_run_stats_.time_pool_insert;
  out.metricas["time_pool_prune"] = last_run_stats_.time_pool_prune;
  out.metricas["time_dual_scoring"] = last_run_stats_.time_dual_scoring;
  out.metricas["time_master_build"] = last_run_stats_.time_master_build;
  out.metricas["time_master_incremental"] = last_run_stats_.time_master_incremental;
  out.metricas["time_master_model_io"] = last_run_stats_.time_master_model_io;
  out.metricas["time_master_parse"] = last_run_stats_.time_master_parse;
  out.metricas["time_master_lp"] = last_run_stats_.total_master_lp_time_sec;
  out.metricas["time_master_mip"] = last_run_stats_.total_master_mip_time_sec;
  out.metricas["time_master_decode"] = last_run_stats_.time_master_decode;
  out.metricas["time_validation"] = last_run_stats_.time_validation;
  out.metricas["time_master_guidance_update"] = last_run_stats_.time_master_guidance_update;
  out.metricas["time_master_objective"] = last_run_stats_.time_master_objective;
  out.metricas["time_state_copy"] = last_run_stats_.time_state_copy;
  out.metricas["time_event_logging"] = last_run_stats_.time_event_logging;
  out.metricas["num_reheats"] = last_run_stats_.reheats_applied;
  out.metricas["reheats_without_improvement"] = last_run_stats_.reheats_without_improvement;
  out.metricas["reheat_effect_mean_pct"] = last_run_stats_.reheat_effect_mean_pct;
  out.metricas["last_active_column_rate"] = last_run_stats_.last_active_column_rate;
  out.etiquetas["best_solution_origin"] = last_run_stats_.best_solution_origin;
  return out;
}

} // namespace alns_spl
