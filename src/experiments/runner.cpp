#include "shared.h"

#include "json_utils.h"

#include "../distancia.h"
#include "../parser.h"
#include "../solucion_inicial.h"

#include <chrono>
#include <cstdlib>
#include <fstream>

#ifdef _MSC_VER
#include <cstring>
static inline int setenv(const char *name, const char *value, int /*overwrite*/) {
    return _putenv_s(name, value);
}
static inline int unsetenv(const char *name) {
    return _putenv_s(name, "");
}
#endif

namespace experiments {

namespace {

class ScopedEnvVar {
public:
  ScopedEnvVar(const std::string &name, const std::string &value) : name_(name) {
    const char *prev = std::getenv(name_.c_str());
    if (prev != nullptr) {
      had_prev_ = true;
      prev_ = prev;
    }
    setenv(name_.c_str(), value.c_str(), 1);
  }

  ~ScopedEnvVar() {
    if (had_prev_) {
      setenv(name_.c_str(), prev_.c_str(), 1);
    } else {
      unsetenv(name_.c_str());
    }
  }

private:
  std::string name_;
  std::string prev_;
  bool had_prev_ = false;
};

std::string relative_to(const fs::path &base, const fs::path &target) {
  return target.lexically_relative(base).string();
}

void escribir_detalle_run_json(const ExperimentRecord &r, const fs::path &ruta) {
  std::ofstream out(ruta);
  out << "{\n";
  out << "  \"workflow\": " << json_str(r.workflow) << ",\n";
  out << "  \"mode\": " << json_str(r.mode) << ",\n";
  out << "  \"run_id\": " << json_str(r.run_id) << ",\n";
  out << "  \"seed\": " << r.seed << ",\n";
  out << "  \"replication\": " << r.replication << ",\n";
  out << "  \"instancia\": " << json_str(r.nombre) << ",\n";
  out << "  \"algoritmo\": " << json_str(r.algoritmo) << ",\n";
  out << "  \"familia\": " << json_str(r.familia) << ",\n";
  out << "  \"settings\": " << json_str(r.settings) << ",\n";
  out << "  \"n\": " << r.num_clientes << ",\n";
  out << "  \"m\": " << r.num_depositos << ",\n";
  out << "  \"costo_inicial\": " << json_dbl(r.costo_inicial) << ",\n";
  out << "  \"costo_final\": " << json_dbl(r.costo_final) << ",\n";
  out << "  \"cd\": " << json_dbl(r.cd) << ",\n";
  out << "  \"cr\": " << json_dbl(r.cr) << ",\n";
  out << "  \"bks\": " << json_dbl(r.bks) << ",\n";
  out << "  \"gap_bks\": " << json_dbl(r.gap_bks) << ",\n";
  out << "  \"cpu_seg\": " << json_dbl(r.tiempo_seg) << ",\n";
  out << "  \"nb_dep\": " << r.nb_dep << ",\n";
  out << "  \"nb_veh\": " << r.nb_veh << ",\n";
  out << "  \"num_eventos\": " << r.eventos.size() << ",\n";
  out << "  \"validacion\": {\n";
  out << "    \"factible\": " << (r.factible ? "true" : "false") << ",\n";
  out << "    \"val_ok\": " << (r.val_ok ? "true" : "false") << ",\n";
  out << "    \"r1\": " << (r.val_r1 ? "true" : "false") << ",\n";
  out << "    \"r3\": " << (r.val_r3 ? "true" : "false") << ",\n";
  out << "    \"r4\": " << (r.val_r4 ? "true" : "false") << ",\n";
  out << "    \"r5\": " << (r.val_r5 ? "true" : "false") << ",\n";
  out << "    \"r6\": " << (r.val_r6 ? "true" : "false") << "\n";
  out << "  },\n";
  out << "  \"artifacts\": {\n";
  out << "    \"solution_json\": " << json_str(r.solution_json_relpath) << ",\n";
  out << "    \"highs_log_dir\": " << json_str(r.highs_log_relpath) << "\n";
  out << "  },\n";
  out << "  \"metricas\": {";
  bool first = true;
  for (const auto &kv : r.metricas) {
    if (!first) {
      out << ',';
    }
    out << "\n    " << json_str(kv.first) << ": " << json_dbl(kv.second);
    first = false;
  }
  if (!r.metricas.empty()) {
    out << '\n';
  }
  out << "  },\n";
  out << "  \"etiquetas\": {";
  first = true;
  for (const auto &kv : r.etiquetas) {
    if (!first) {
      out << ',';
    }
    out << "\n    " << json_str(kv.first) << ": " << json_str(kv.second);
    first = false;
  }
  if (!r.etiquetas.empty()) {
    out << '\n';
  }
  out << "  },\n";
  out << "  \"historial_mejoras\": [";
  for (std::size_t i = 0; i < r.historial_mejoras.size(); ++i) {
    if (i > 0) {
      out << ',';
    }
    out << "\n    {\"iter\": " << r.historial_mejoras[i].first
        << ", \"costo\": " << json_dbl(r.historial_mejoras[i].second) << '}';
  }
  if (!r.historial_mejoras.empty()) {
    out << '\n';
  }
  out << "  ],\n";
  out << "  \"historial_diversidad\": [";
  for (std::size_t i = 0; i < r.historial_diversidad.size(); ++i) {
    if (i > 0) {
      out << ',';
    }
    out << "\n    {\"iter\": " << r.historial_diversidad[i].first
        << ", \"valor\": " << json_dbl(r.historial_diversidad[i].second) << '}';
  }
  if (!r.historial_diversidad.empty()) {
    out << '\n';
  }
  out << "  ],\n";
  out << "  \"eventos\": [";
  for (std::size_t i = 0; i < r.eventos.size(); ++i) {
    if (i > 0) {
      out << ',';
    }
    const auto &ev = r.eventos[i];
    out << "\n    {\"iteration\": " << ev.iteration
        << ", \"master_call_id\": " << ev.master_call_id
        << ", \"elapsed_sec\": " << json_dbl(ev.elapsed_sec)
        << ", \"current_cost\": " << json_dbl(ev.current_cost)
        << ", \"best_cost\": " << json_dbl(ev.best_cost)
        << ", \"event_type\": " << json_str(ev.event_type)
        << ", \"operator_destroy\": " << json_str(ev.operator_destroy)
        << ", \"operator_repair\": " << json_str(ev.operator_repair)
        << ", \"accepted\": " << (ev.accepted ? "true" : "false")
        << ", \"temperature\": " << json_dbl(ev.temperature)
        << ", \"pool_size\": " << ev.pool_size
        << ", \"cost_before_master\": " << json_dbl(ev.cost_before_master)
        << ", \"lp_objective\": " << json_dbl(ev.lp_objective)
        << ", \"mip_objective\": " << json_dbl(ev.mip_objective)
        << ", \"decoded_cost\": " << json_dbl(ev.decoded_cost)
        << ", \"cost_after_local_search\": " << json_dbl(ev.cost_after_local_search)
        << ", \"incumbent_before\": " << json_dbl(ev.incumbent_before)
        << ", \"incumbent_after\": " << json_dbl(ev.incumbent_after)
        << ", \"reinjected\": " << (ev.reinjected ? "true" : "false")
        << ", \"accepted_as_current\": " << (ev.accepted_as_current ? "true" : "false")
        << ", \"became_global_best\": " << (ev.became_global_best ? "true" : "false")
        << ", \"delta_master_pct\": " << json_dbl(ev.delta_master_pct)
        << ", \"delta_post_ls_pct\": " << json_dbl(ev.delta_post_ls_pct)
        << ", \"delta_inc_pct\": " << json_dbl(ev.delta_inc_pct)
        << ", \"master_type\": " << json_str(ev.master_type)
        << ", \"master_status\": " << json_str(ev.master_status)
        << ", \"master_runtime\": " << json_dbl(ev.master_runtime)
        << ", \"master_objective\": " << json_dbl(ev.master_objective)
        << ", \"master_bound\": " << json_dbl(ev.master_bound)
        << ", \"master_gap\": " << json_dbl(ev.master_gap)
        << ", \"master_wall_time\": " << json_dbl(ev.master_wall_time)
        << ", \"master_time_budget\": " << json_dbl(ev.master_time_budget)
        << ", \"num_columns\": " << ev.num_columns
        << ", \"num_active_columns\": " << ev.num_active_columns
        << ", \"num_open_depots\": " << ev.num_open_depots
        << ", \"time_master_build\": " << json_dbl(ev.time_master_build)
        << ", \"time_master_incremental\": " << json_dbl(ev.time_master_incremental)
        << ", \"time_master_model_io\": " << json_dbl(ev.time_master_model_io)
        << ", \"time_master_parse\": " << json_dbl(ev.time_master_parse)
        << ", \"time_master_decode\": " << json_dbl(ev.time_master_decode)
        << ", \"time_validation\": " << json_dbl(ev.time_validation)
        << ", \"time_master_guidance_update\": " << json_dbl(ev.time_master_guidance_update)
        << ", \"time_master_objective\": " << json_dbl(ev.time_master_objective)
        << ", \"time_state_copy\": " << json_dbl(ev.time_state_copy)
        << ", \"time_event_logging\": " << json_dbl(ev.time_event_logging)
        << ", \"dual_customer_mean\": " << json_dbl(ev.dual_customer_mean)
        << ", \"dual_customer_max\": " << json_dbl(ev.dual_customer_max)
        << ", \"dual_customer_std\": " << json_dbl(ev.dual_customer_std)
        << ", \"dual_customer_min\": " << json_dbl(ev.dual_customer_min)
        << ", \"dual_customer_l1\": " << json_dbl(ev.dual_customer_l1)
        << ", \"dual_customer_l2\": " << json_dbl(ev.dual_customer_l2)
        << ", \"dual_customer_nonzero_pct\": " << json_dbl(ev.dual_customer_nonzero_pct)
        << ", \"dual_customer_entropy\": " << json_dbl(ev.dual_customer_entropy)
        << ", \"dual_customer_top10_mass\": " << json_dbl(ev.dual_customer_top10_mass)
        << ", \"dual_customer_top20_mass\": " << json_dbl(ev.dual_customer_top20_mass)
        << ", \"dual_depot_mean\": " << json_dbl(ev.dual_depot_mean)
        << ", \"dual_depot_max\": " << json_dbl(ev.dual_depot_max)
        << ", \"dual_depot_std\": " << json_dbl(ev.dual_depot_std)
        << ", \"dual_depot_min\": " << json_dbl(ev.dual_depot_min)
        << ", \"dual_depot_l1\": " << json_dbl(ev.dual_depot_l1)
        << ", \"dual_depot_l2\": " << json_dbl(ev.dual_depot_l2)
        << ", \"dual_depot_nonzero_pct\": " << json_dbl(ev.dual_depot_nonzero_pct)
        << ", \"dual_depot_entropy\": " << json_dbl(ev.dual_depot_entropy)
        << ", \"dual_depot_top1_mass\": " << json_dbl(ev.dual_depot_top1_mass)
        << ", \"dual_depot_top2_mass\": " << json_dbl(ev.dual_depot_top2_mass)
        << ", \"num_positive_duals\": " << ev.num_positive_duals
        << ", \"lp_optimal\": " << (ev.lp_optimal ? "true" : "false")
        << ", \"master_call_reason\": " << json_str(ev.master_call_reason)
        << ", \"dual_customer_spearman_prev\": " << json_dbl(ev.dual_customer_spearman_prev)
        << ", \"dual_customer_cosine_prev\": " << json_dbl(ev.dual_customer_cosine_prev)
        << ", \"dual_customer_top10_jaccard_prev\": " << json_dbl(ev.dual_customer_top10_jaccard_prev)
        << ", \"dual_customer_top20_jaccard_prev\": " << json_dbl(ev.dual_customer_top20_jaccard_prev)
        << ", \"dual_depot_spearman_prev\": " << json_dbl(ev.dual_depot_spearman_prev)
        << ", \"dual_depot_cosine_prev\": " << json_dbl(ev.dual_depot_cosine_prev)
        << ", \"mip_incumbent\": " << json_dbl(ev.mip_incumbent)
        << ", \"mip_bound\": " << json_dbl(ev.mip_bound)
        << ", \"mip_gap\": " << json_dbl(ev.mip_gap)
        << ", \"termination_reason\": " << json_str(ev.termination_reason)
        << ", \"temperature_before\": " << json_dbl(ev.temperature_before)
        << ", \"temperature_after\": " << json_dbl(ev.temperature_after)
        << ", \"best_cost_before\": " << json_dbl(ev.best_cost_before)
        << ", \"best_cost_after_window\": " << json_dbl(ev.best_cost_after_window)
        << ", \"evaluation_window\": " << ev.evaluation_window
        << ", \"master_calls\": " << ev.master_calls
        << ", \"reheats\": " << ev.reheats
        << ", \"accepted_moves\": " << ev.accepted_moves
        << ", \"seg_dual_guided_calls\": " << ev.seg_dual_guided_calls
        << ", \"seg_dual_guided_improvements\": " << ev.seg_dual_guided_improvements
        << ", \"seg_dual_guided_mean_gain\": " << json_dbl(ev.seg_dual_guided_mean_gain)
        << ", \"seg_conventional_calls\": " << ev.seg_conventional_calls
        << ", \"seg_conventional_improvements\": " << ev.seg_conventional_improvements
        << ", \"seg_conventional_mean_gain\": " << json_dbl(ev.seg_conventional_mean_gain)
        << ", \"dual_guided_selected\": " << (ev.dual_guided_selected ? "true" : "false")
        << ", \"destroy_operator_selected\": " << json_str(ev.destroy_operator_selected)
        << ", \"destroy_operator_executed\": " << json_str(ev.destroy_operator_executed)
        << ", \"objective_before_destroy\": " << json_dbl(ev.objective_before_destroy)
        << ", \"objective_after_repair\": " << json_dbl(ev.objective_after_repair)
        << ", \"gain_after_repair_pct\": " << json_dbl(ev.gain_after_repair_pct)
        << ", \"context_gate_applicable\": " << (ev.context_gate_applicable ? "true" : "false")
        << ", \"context_gate_passed\": " << (ev.context_gate_passed ? "true" : "false")
        << ", \"iterations_since_best\": " << ev.iterations_since_best
        << ", \"seconds_since_best\": " << json_dbl(ev.seconds_since_best)
        << ", \"context_gate_failure_reason\": " << json_str(ev.context_gate_failure_reason)
        << '}';
  }
  if (!r.eventos.empty()) {
    out << '\n';
  }
  out << "  ],\n";
  out << "  \"master_calls\": [";
  for (std::size_t i = 0; i < r.master_calls.size(); ++i) {
    if (i > 0) {
      out << ',';
    }
    const auto &mc = r.master_calls[i];
    out << "\n    {\"master_call_id\": " << mc.master_call_id
        << ", \"iteration\": " << mc.iteration
        << ", \"elapsed_sec\": " << json_dbl(mc.elapsed_sec)
        << ", \"final_pass\": " << (mc.final_pass ? "true" : "false")
        << ", \"reason\": " << json_str(mc.reason)
        << ", \"pool_unique_routes\": " << mc.pool_unique_routes
        << ", \"pool_total_observations\": " << mc.pool_total_observations
        << ", \"pool_distinct_parent_states\": " << mc.pool_distinct_parent_states
        << ", \"pool_duplicate_rate\": " << json_dbl(mc.pool_duplicate_rate)
        << ", \"selected_route_count\": " << mc.selected_route_count
        << ", \"selected_parent_state_count\": " << mc.selected_parent_state_count
        << ", \"selected_multi_parent_route_rate\": " << json_dbl(mc.selected_multi_parent_route_rate)
        << ", \"selected_reused_route_rate\": " << json_dbl(mc.selected_reused_route_rate)
        << ", \"customer_duals\": [";
    for (std::size_t j = 0; j < mc.customer_duals.size(); ++j) {
      if (j > 0) out << ", ";
      out << json_dbl(mc.customer_duals[j]);
    }
    out << "], \"depot_duals\": [";
    for (std::size_t j = 0; j < mc.depot_duals.size(); ++j) {
      if (j > 0) out << ", ";
      out << "{\"depot_id\": " << mc.depot_duals[j].depot_id
          << ", \"dual\": " << json_dbl(mc.depot_duals[j].dual)
          << ", \"slack\": " << json_dbl(mc.depot_duals[j].slack) << '}';
    }
    out << "], \"selected_routes\": [";
    for (std::size_t j = 0; j < mc.selected_routes.size(); ++j) {
      if (j > 0) out << ", ";
      const auto &sr = mc.selected_routes[j];
      out << "{\"route_key\": " << json_str(sr.route_key)
          << ", \"depot_id\": " << sr.depot_id
          << ", \"clientes\": [";
      for (std::size_t k = 0; k < sr.clientes.size(); ++k) {
        if (k > 0) out << ", ";
        out << sr.clientes[k];
      }
      out << "]"
          << ", \"route_cost\": " << json_dbl(sr.route_cost)
          << ", \"reduced_cost\": " << json_dbl(sr.reduced_cost)
          << ", \"observations\": " << sr.observations
          << ", \"parent_state_count\": " << sr.parent_state_count
          << ", \"source_initial_count\": " << sr.source_initial_count
          << ", \"source_alns_count\": " << sr.source_alns_count
          << ", \"source_master_count\": " << sr.source_master_count
          << '}';
    }
    out << "]}";
  }
  if (!r.master_calls.empty()) {
    out << '\n';
  }
  out << "  ]\n";
  out << "}\n";
}

} // namespace

ExperimentRecord ejecutar_receta_en_instancia(const std::string &ruta_dat,
                                              const std::map<std::string, double> &bks_map,
                                              const ExperimentRecipe &recipe,
                                              const RunArtifacts &artifacts) {
  ExperimentRecord res;
  auto inst = leer_instancia(ruta_dat);
  auto mat = construir_matriz_distancias(inst);
  auto sol_inicial = generar_solucion_inicial(inst, mat);

  res.workflow = artifacts.workflow;
  res.mode = artifacts.mode;
  res.run_id = artifacts.run_id;
  res.seed = recipe.seed;
  res.replication = recipe.replication;
  res.algoritmo = recipe.etiqueta;
  res.familia = recipe.familia;
  res.nombre = inst.nombre;
  res.num_clientes = inst.num_clientes;
  res.num_depositos = inst.num_depositos;
  res.costo_inicial = sol_inicial.objective();
  res.settings = recipe.settings + ";seed=" + std::to_string(recipe.seed) +
                 ";replication=" + std::to_string(recipe.replication);
  if (recipe.time_limit_sec_override > 0.0) {
    res.settings += ";time_limit_override=" + std::to_string(recipe.time_limit_sec_override);
  }

  auto it = bks_map.find(inst.nombre);
  if (it != bks_map.end()) {
    res.bks = it->second;
  }

  auto algo = recipe.crear(inst.num_clientes, inst.num_depositos, recipe.seed,
                           recipe.time_limit_sec_override);
  const std::string stem = sanitize_token(inst.nombre.empty() ? fs::path(ruta_dat).stem().string() : inst.nombre);
  const std::string base_name = stem + "__" + sanitize_token(recipe.etiqueta) +
                                "__seed" + std::to_string(recipe.seed) +
                                "__rep" + std::to_string(recipe.replication);
  const fs::path highs_log_dir = artifacts.logs_dir / base_name;
  fs::create_directories(highs_log_dir);
  ScopedEnvVar scoped_highs_dir("ALNS_SPL_HIGHS_BASE_DIR", highs_log_dir.string());

  const auto t0 = std::chrono::steady_clock::now();
  auto resultado = algo->ejecutar(sol_inicial);
  const auto t1 = std::chrono::steady_clock::now();

  res.costo_final = resultado.costo_final;
  res.tiempo_seg = std::chrono::duration<double>(t1 - t0).count();
  res.historial_mejoras = resultado.historial_mejoras;
  res.historial_diversidad = resultado.historial_diversidad;
  res.eventos = std::move(resultado.eventos);
  res.master_calls = std::move(resultado.master_calls);
  const auto &mejor = resultado.mejor_estado;
  descomponer_costo(mejor, res.cd, res.cr);
  res.nb_dep = static_cast<int>(mejor.depositos_abiertos.size());
  for (const auto &[d, l] : mejor.rutas) {
    (void)d;
    res.nb_veh += static_cast<int>(l.size());
  }

  const auto validation_start = std::chrono::steady_clock::now();
  auto val = validar_solucion(mejor, false);
  const double validation_time_sec =
      std::chrono::duration<double>(std::chrono::steady_clock::now() - validation_start).count();
  res.factible = val.factible;
  res.val_ok = val.factible;
  res.val_r1 = val.r1_ok;
  res.val_r3 = val.r3_ok;
  res.val_r4 = val.r4_ok;
  res.val_r5 = val.r5_ok;
  res.val_r6 = val.r6_ok;
  if (res.bks > 0.0) {
    res.gap_bks = (res.costo_final - res.bks) / res.bks * 100.0;
  }

  EstadisticasAlgoritmo stats = algo->estadisticas();
  res.metricas = std::move(stats.metricas);
  res.etiquetas = std::move(stats.etiquetas);
  res.metricas["time_validation"] += validation_time_sec;

  const fs::path solution_path = artifacts.runs_dir / (base_name + "__solution.json");
  exportar_solucion_json(mejor, solution_path.string());
  res.solution_json_relpath = relative_to(artifacts.root_dir, solution_path);
  res.highs_log_relpath = relative_to(artifacts.root_dir, highs_log_dir);

  const fs::path detail_path = artifacts.runs_dir / (base_name + ".json");
  res.detail_json_relpath = relative_to(artifacts.root_dir, detail_path);
  escribir_detalle_run_json(res, detail_path);

  return res;
}

} // namespace experiments
