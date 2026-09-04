#include "shared.h"

#include <fstream>
#include <iomanip>

namespace experiments {

void exportar_registros_csv(const std::vector<ExperimentRecord> &registros,
                            const std::string &ruta) {
  std::ofstream f(ruta);
  f << "instancia,algoritmo,familia,workflow,mode,run_id,seed,replication,n,m,costo_inicial,cd,cr,costo_final,bks,gap_bks_pct,cpu_seg,"
       "nb_dep,nb_veh,factible,val_ok,val_r1,val_r3,val_r4,val_r5,val_r6,settings,"
       "best_solution_origin,master_lp_time_sec,master_mip_time_sec,master_invocations_total,reinyecciones,"
       "active_column_rate,random_removal_weight,worst_removal_weight,shaw_removal_weight,route_removal_weight,"
       "depot_closing_weight,dual_customer_weight,dual_depot_weight,pool_prunings,"
       "time_destroy,time_repair,time_local_search,time_acceptance,time_pool_insert,time_pool_prune,"
       "time_dual_scoring,time_master_build,time_master_incremental,time_master_model_io,time_master_parse,"
       "time_master_lp,time_master_mip,time_master_decode,time_validation,time_master_guidance_update,"
       "time_master_objective,time_state_copy,time_event_logging,"
       "num_reheats,reheats_without_improvement,reheat_effect_mean_pct,"
       "detail_json,solution_json,highs_log_dir\n";
  for (const auto &r : registros) {
    f << r.nombre << ',' << r.algoritmo << ',' << r.familia << ','
      << r.workflow << ',' << r.mode << ',' << r.run_id << ','
      << r.seed << ',' << r.replication << ','
      << r.num_clientes << ',' << r.num_depositos << ','
      << std::fixed << std::setprecision(4)
      << r.costo_inicial << ',' << r.cd << ',' << r.cr << ',' << r.costo_final << ','
      << r.bks << ',' << r.gap_bks << ',' << r.tiempo_seg << ','
      << r.nb_dep << ',' << r.nb_veh << ','
      << (r.factible ? 1 : 0) << ',' << (r.val_ok ? 1 : 0) << ','
      << (r.val_r1 ? 1 : 0) << ',' << (r.val_r3 ? 1 : 0) << ','
      << (r.val_r4 ? 1 : 0) << ',' << (r.val_r5 ? 1 : 0) << ',' << (r.val_r6 ? 1 : 0) << ','
      << '"' << r.settings << '"' << ','
      << label_or(r, "best_solution_origin", "n/a") << ','
      << metric_or(r, "total_master_lp_time_sec") << ','
      << metric_or(r, "total_master_mip_time_sec") << ','
      << metric_or(r, "master_invocations_total") << ','
      << metric_or(r, "reinyecciones") << ','
      << metric_or(r, "last_active_column_rate") << ','
      << metric_or(r, "random_removal_weight") << ','
      << metric_or(r, "worst_removal_weight") << ','
      << metric_or(r, "shaw_removal_weight") << ','
      << metric_or(r, "route_removal_weight") << ','
      << metric_or(r, "depot_closing_weight") << ','
      << metric_or(r, "dual_guided_operator_weight") << ','
      << metric_or(r, "dual_depot_operator_weight") << ','
      << metric_or(r, "pool_prunings") << ','
      << metric_or(r, "time_destroy") << ','
      << metric_or(r, "time_repair") << ','
      << metric_or(r, "time_local_search") << ','
      << metric_or(r, "time_acceptance") << ','
      << metric_or(r, "time_pool_insert") << ','
       << metric_or(r, "time_pool_prune") << ','
       << metric_or(r, "time_dual_scoring") << ','
       << metric_or(r, "time_master_build") << ','
       << metric_or(r, "time_master_incremental") << ','
       << metric_or(r, "time_master_model_io") << ','
       << metric_or(r, "time_master_parse") << ','
       << metric_or(r, "time_master_lp") << ','
       << metric_or(r, "time_master_mip") << ','
       << metric_or(r, "time_master_decode") << ','
       << metric_or(r, "time_validation") << ','
       << metric_or(r, "time_master_guidance_update") << ','
       << metric_or(r, "time_master_objective") << ','
       << metric_or(r, "time_state_copy") << ','
       << metric_or(r, "time_event_logging") << ','
       << metric_or(r, "num_reheats") << ','
      << metric_or(r, "reheats_without_improvement") << ','
      << metric_or(r, "reheat_effect_mean_pct") << ','
      << r.detail_json_relpath << ',' << r.solution_json_relpath << ',' << r.highs_log_relpath << '\n';
  }
}

void exportar_eventos_csv(const std::vector<ExperimentRecord> &registros,
                          const std::string &ruta) {
  std::ofstream f(ruta);
  f << "instance,algorithm,seed,replication,iteration,elapsed_sec,current_cost,best_cost,event_type,"
       "operator_destroy,operator_repair,accepted,temperature,pool_size,master_call_id,"
       "cost_before_master,lp_objective,mip_objective,decoded_cost,cost_after_local_search,"
       "incumbent_before,incumbent_after,reinjected,accepted_as_current,became_global_best,"
       "delta_master_pct,delta_post_ls_pct,delta_inc_pct,master_type,master_status,master_runtime,"
       "master_objective,master_bound,master_gap,master_wall_time,master_time_budget,"
       "num_columns,num_active_columns,num_open_depots,time_master_build,time_master_incremental,"
       "time_master_model_io,time_master_parse,time_master_decode,time_validation,"
       "time_master_guidance_update,time_master_objective,time_state_copy,time_event_logging,"
       "dual_customer_mean,dual_customer_max,dual_customer_std,dual_depot_mean,dual_depot_max,"
       "num_positive_duals,mip_incumbent,mip_bound,mip_gap,termination_reason,"
       "temperature_before,temperature_after,best_cost_before,best_cost_after_window,evaluation_window,"
       "master_calls,reheats,accepted_moves,"
       "dual_customer_min,dual_customer_l1,dual_customer_l2,dual_customer_nonzero_pct,"
       "dual_customer_entropy,dual_customer_top10_mass,dual_customer_top20_mass,"
       "dual_depot_std,dual_depot_min,dual_depot_l1,dual_depot_l2,dual_depot_nonzero_pct,"
       "dual_depot_entropy,dual_depot_top1_mass,dual_depot_top2_mass,"
       "lp_optimal,master_call_reason,"
       "dual_customer_spearman_prev,dual_customer_cosine_prev,"
       "dual_customer_top10_jaccard_prev,dual_customer_top20_jaccard_prev,"
       "dual_depot_spearman_prev,dual_depot_cosine_prev,"
       "seg_dual_guided_calls,seg_dual_guided_improvements,seg_dual_guided_mean_gain,"
       "seg_conventional_calls,seg_conventional_improvements,seg_conventional_mean_gain,"
       "dual_guided_selected,destroy_operator_selected,destroy_operator_executed,"
       "objective_before_destroy,objective_after_repair,gain_after_repair_pct,"
       "dual_gate_applicable,dual_gate_passed,dual_gate_density,dual_gate_jaccard,"
       "dual_gate_cosine,dual_gate_failure_reason,"
       "context_gate_applicable,context_gate_passed,iterations_since_best,seconds_since_best,context_gate_failure_reason\n";
  for (const auto &r : registros) {
    for (const auto &ev : r.eventos) {
      f << r.nombre << ',' << r.algoritmo << ',' << r.seed << ',' << r.replication << ','
        << ev.iteration << ',' << std::fixed << std::setprecision(6)
        << ev.elapsed_sec << ',' << ev.current_cost << ',' << ev.best_cost << ','
        << ev.event_type << ',' << ev.operator_destroy << ',' << ev.operator_repair << ','
        << (ev.accepted ? 1 : 0) << ',' << ev.temperature << ',' << ev.pool_size << ','
        << ev.master_call_id << ',' << ev.cost_before_master << ',' << ev.lp_objective << ','
        << ev.mip_objective << ',' << ev.decoded_cost << ',' << ev.cost_after_local_search << ','
        << ev.incumbent_before << ',' << ev.incumbent_after << ',' << (ev.reinjected ? 1 : 0) << ','
        << (ev.accepted_as_current ? 1 : 0) << ',' << (ev.became_global_best ? 1 : 0) << ','
        << ev.delta_master_pct << ',' << ev.delta_post_ls_pct << ',' << ev.delta_inc_pct << ','
        << ev.master_type << ',' << ev.master_status << ',' << ev.master_runtime << ','
        << ev.master_objective << ',' << ev.master_bound << ',' << ev.master_gap << ','
        << ev.master_wall_time << ',' << ev.master_time_budget << ','
        << ev.num_columns << ',' << ev.num_active_columns << ',' << ev.num_open_depots << ','
        << ev.time_master_build << ',' << ev.time_master_incremental << ','
        << ev.time_master_model_io << ',' << ev.time_master_parse << ','
        << ev.time_master_decode << ',' << ev.time_validation << ','
        << ev.time_master_guidance_update << ',' << ev.time_master_objective << ','
        << ev.time_state_copy << ',' << ev.time_event_logging << ','
        << ev.dual_customer_mean << ',' << ev.dual_customer_max << ',' << ev.dual_customer_std << ','
        << ev.dual_depot_mean << ',' << ev.dual_depot_max << ',' << ev.num_positive_duals << ','
        << ev.mip_incumbent << ',' << ev.mip_bound << ',' << ev.mip_gap << ','
        << ev.termination_reason << ',' << ev.temperature_before << ',' << ev.temperature_after << ','
        << ev.best_cost_before << ',' << ev.best_cost_after_window << ',' << ev.evaluation_window << ','
        << ev.master_calls << ',' << ev.reheats << ',' << ev.accepted_moves << ','
        << ev.dual_customer_min << ',' << ev.dual_customer_l1 << ',' << ev.dual_customer_l2 << ','
        << ev.dual_customer_nonzero_pct << ',' << ev.dual_customer_entropy << ','
        << ev.dual_customer_top10_mass << ',' << ev.dual_customer_top20_mass << ','
        << ev.dual_depot_std << ',' << ev.dual_depot_min << ',' << ev.dual_depot_l1 << ','
        << ev.dual_depot_l2 << ',' << ev.dual_depot_nonzero_pct << ','
        << ev.dual_depot_entropy << ',' << ev.dual_depot_top1_mass << ',' << ev.dual_depot_top2_mass << ','
        << (ev.lp_optimal ? 1 : 0) << ',' << ev.master_call_reason << ','
        << ev.dual_customer_spearman_prev << ',' << ev.dual_customer_cosine_prev << ','
        << ev.dual_customer_top10_jaccard_prev << ',' << ev.dual_customer_top20_jaccard_prev << ','
        << ev.dual_depot_spearman_prev << ',' << ev.dual_depot_cosine_prev << ','
        << ev.seg_dual_guided_calls << ',' << ev.seg_dual_guided_improvements << ','
        << ev.seg_dual_guided_mean_gain << ',' << ev.seg_conventional_calls << ','
        << ev.seg_conventional_improvements << ',' << ev.seg_conventional_mean_gain << ','
        << (ev.dual_guided_selected ? 1 : 0) << ',' << ev.destroy_operator_selected << ','
        << ev.destroy_operator_executed << ',' << ev.objective_before_destroy << ','
        << ev.objective_after_repair << ',' << ev.gain_after_repair_pct << ','
        << (ev.dual_gate_applicable ? 1 : 0) << ',' << (ev.dual_gate_passed ? 1 : 0) << ','
        << ev.dual_gate_density << ',' << ev.dual_gate_jaccard << ','
        << ev.dual_gate_cosine << ',' << ev.dual_gate_failure_reason << ','
        << (ev.context_gate_applicable ? 1 : 0) << ',' << (ev.context_gate_passed ? 1 : 0) << ','
        << ev.iterations_since_best << ',' << ev.seconds_since_best << ','
        << ev.context_gate_failure_reason << '\n';
    }
  }
}

void escribir_cabecera_registros_csv(std::ostream &f) {
  f << "instancia,algoritmo,familia,workflow,mode,run_id,seed,replication,n,m,costo_inicial,cd,cr,costo_final,bks,gap_bks_pct,cpu_seg,"
       "nb_dep,nb_veh,factible,val_ok,val_r1,val_r3,val_r4,val_r5,val_r6,settings,"
       "best_solution_origin,master_lp_time_sec,master_mip_time_sec,master_invocations_total,reinyecciones,"
       "active_column_rate,random_removal_weight,worst_removal_weight,shaw_removal_weight,route_removal_weight,"
       "depot_closing_weight,dual_customer_weight,dual_depot_weight,pool_prunings,"
       "time_destroy,time_repair,time_local_search,time_acceptance,time_pool_insert,time_pool_prune,"
       "time_dual_scoring,time_master_build,time_master_incremental,time_master_model_io,time_master_parse,"
       "time_master_lp,time_master_mip,time_master_decode,time_validation,time_master_guidance_update,"
       "time_master_objective,time_state_copy,time_event_logging,"
       "num_reheats,reheats_without_improvement,reheat_effect_mean_pct,"
       "detail_json,solution_json,highs_log_dir\n";
}

void escribir_registro_csv(std::ostream &f, const ExperimentRecord &r) {
  f << r.nombre << ',' << r.algoritmo << ',' << r.familia << ','
    << r.workflow << ',' << r.mode << ',' << r.run_id << ','
    << r.seed << ',' << r.replication << ','
    << r.num_clientes << ',' << r.num_depositos << ','
    << std::fixed << std::setprecision(4)
    << r.costo_inicial << ',' << r.cd << ',' << r.cr << ',' << r.costo_final << ','
    << r.bks << ',' << r.gap_bks << ',' << r.tiempo_seg << ','
    << r.nb_dep << ',' << r.nb_veh << ','
    << (r.factible ? 1 : 0) << ',' << (r.val_ok ? 1 : 0) << ','
    << (r.val_r1 ? 1 : 0) << ',' << (r.val_r3 ? 1 : 0) << ','
    << (r.val_r4 ? 1 : 0) << ',' << (r.val_r5 ? 1 : 0) << ',' << (r.val_r6 ? 1 : 0) << ','
    << '"' << r.settings << '"' << ','
    << label_or(r, "best_solution_origin", "n/a") << ','
    << metric_or(r, "total_master_lp_time_sec") << ','
    << metric_or(r, "total_master_mip_time_sec") << ','
    << metric_or(r, "master_invocations_total") << ','
    << metric_or(r, "reinyecciones") << ','
    << metric_or(r, "last_active_column_rate") << ','
    << metric_or(r, "random_removal_weight") << ','
    << metric_or(r, "worst_removal_weight") << ','
    << metric_or(r, "shaw_removal_weight") << ','
    << metric_or(r, "route_removal_weight") << ','
    << metric_or(r, "depot_closing_weight") << ','
    << metric_or(r, "dual_guided_operator_weight") << ','
    << metric_or(r, "dual_depot_operator_weight") << ','
    << metric_or(r, "pool_prunings") << ','
    << metric_or(r, "time_destroy") << ','
    << metric_or(r, "time_repair") << ','
    << metric_or(r, "time_local_search") << ','
    << metric_or(r, "time_acceptance") << ','
    << metric_or(r, "time_pool_insert") << ','
    << metric_or(r, "time_pool_prune") << ','
    << metric_or(r, "time_dual_scoring") << ','
    << metric_or(r, "time_master_build") << ','
    << metric_or(r, "time_master_incremental") << ','
    << metric_or(r, "time_master_model_io") << ','
    << metric_or(r, "time_master_parse") << ','
    << metric_or(r, "time_master_lp") << ','
    << metric_or(r, "time_master_mip") << ','
    << metric_or(r, "time_master_decode") << ','
    << metric_or(r, "time_validation") << ','
    << metric_or(r, "time_master_guidance_update") << ','
    << metric_or(r, "time_master_objective") << ','
    << metric_or(r, "time_state_copy") << ','
    << metric_or(r, "time_event_logging") << ','
    << metric_or(r, "num_reheats") << ','
    << metric_or(r, "reheats_without_improvement") << ','
    << metric_or(r, "reheat_effect_mean_pct") << ','
    << r.detail_json_relpath << ',' << r.solution_json_relpath << ',' << r.highs_log_relpath << '\n';
}

void escribir_cabecera_eventos_csv(std::ostream &f) {
  f << "instance,algorithm,seed,replication,iteration,elapsed_sec,current_cost,best_cost,event_type,"
       "operator_destroy,operator_repair,accepted,temperature,pool_size,master_call_id,"
       "cost_before_master,lp_objective,mip_objective,decoded_cost,cost_after_local_search,"
       "incumbent_before,incumbent_after,reinjected,accepted_as_current,became_global_best,"
       "delta_master_pct,delta_post_ls_pct,delta_inc_pct,master_type,master_status,master_runtime,"
       "master_objective,master_bound,master_gap,master_wall_time,master_time_budget,"
       "num_columns,num_active_columns,num_open_depots,time_master_build,time_master_incremental,"
       "time_master_model_io,time_master_parse,time_master_decode,time_validation,"
       "time_master_guidance_update,time_master_objective,time_state_copy,time_event_logging,"
       "dual_customer_mean,dual_customer_max,dual_customer_std,dual_depot_mean,dual_depot_max,"
       "num_positive_duals,mip_incumbent,mip_bound,mip_gap,termination_reason,"
       "temperature_before,temperature_after,best_cost_before,best_cost_after_window,evaluation_window,"
       "master_calls,reheats,accepted_moves,"
       "dual_customer_min,dual_customer_l1,dual_customer_l2,dual_customer_nonzero_pct,"
       "dual_customer_entropy,dual_customer_top10_mass,dual_customer_top20_mass,"
       "dual_depot_std,dual_depot_min,dual_depot_l1,dual_depot_l2,dual_depot_nonzero_pct,"
       "dual_depot_entropy,dual_depot_top1_mass,dual_depot_top2_mass,"
       "lp_optimal,master_call_reason,"
       "dual_customer_spearman_prev,dual_customer_cosine_prev,"
       "dual_customer_top10_jaccard_prev,dual_customer_top20_jaccard_prev,"
       "dual_depot_spearman_prev,dual_depot_cosine_prev,"
       "seg_dual_guided_calls,seg_dual_guided_improvements,seg_dual_guided_mean_gain,"
       "seg_conventional_calls,seg_conventional_improvements,seg_conventional_mean_gain,"
       "dual_guided_selected,destroy_operator_selected,destroy_operator_executed,"
       "objective_before_destroy,objective_after_repair,gain_after_repair_pct,"
       "dual_gate_applicable,dual_gate_passed,dual_gate_density,dual_gate_jaccard,dual_gate_cosine,dual_gate_failure_reason,"
       "context_gate_applicable,context_gate_passed,iterations_since_best,seconds_since_best,context_gate_failure_reason\n";
}

void escribir_eventos_record_csv(std::ostream &f, const ExperimentRecord &r) {
  for (const auto &ev : r.eventos) {
    f << r.nombre << ',' << r.algoritmo << ',' << r.seed << ',' << r.replication << ','
      << ev.iteration << ',' << std::fixed << std::setprecision(6)
      << ev.elapsed_sec << ',' << ev.current_cost << ',' << ev.best_cost << ','
      << ev.event_type << ',' << ev.operator_destroy << ',' << ev.operator_repair << ','
      << (ev.accepted ? 1 : 0) << ',' << ev.temperature << ',' << ev.pool_size << ','
      << ev.master_call_id << ',' << ev.cost_before_master << ',' << ev.lp_objective << ','
      << ev.mip_objective << ',' << ev.decoded_cost << ',' << ev.cost_after_local_search << ','
      << ev.incumbent_before << ',' << ev.incumbent_after << ',' << (ev.reinjected ? 1 : 0) << ','
      << (ev.accepted_as_current ? 1 : 0) << ',' << (ev.became_global_best ? 1 : 0) << ','
      << ev.delta_master_pct << ',' << ev.delta_post_ls_pct << ',' << ev.delta_inc_pct << ','
      << ev.master_type << ',' << ev.master_status << ',' << ev.master_runtime << ','
      << ev.master_objective << ',' << ev.master_bound << ',' << ev.master_gap << ','
      << ev.master_wall_time << ',' << ev.master_time_budget << ','
      << ev.num_columns << ',' << ev.num_active_columns << ',' << ev.num_open_depots << ','
      << ev.time_master_build << ',' << ev.time_master_incremental << ','
      << ev.time_master_model_io << ',' << ev.time_master_parse << ','
      << ev.time_master_decode << ',' << ev.time_validation << ','
      << ev.time_master_guidance_update << ',' << ev.time_master_objective << ','
      << ev.time_state_copy << ',' << ev.time_event_logging << ','
      << ev.dual_customer_mean << ',' << ev.dual_customer_max << ',' << ev.dual_customer_std << ','
      << ev.dual_depot_mean << ',' << ev.dual_depot_max << ',' << ev.num_positive_duals << ','
      << ev.mip_incumbent << ',' << ev.mip_bound << ',' << ev.mip_gap << ','
      << ev.termination_reason << ',' << ev.temperature_before << ',' << ev.temperature_after << ','
      << ev.best_cost_before << ',' << ev.best_cost_after_window << ',' << ev.evaluation_window << ','
      << ev.master_calls << ',' << ev.reheats << ',' << ev.accepted_moves << ','
      << ev.dual_customer_min << ',' << ev.dual_customer_l1 << ',' << ev.dual_customer_l2 << ','
      << ev.dual_customer_nonzero_pct << ',' << ev.dual_customer_entropy << ','
      << ev.dual_customer_top10_mass << ',' << ev.dual_customer_top20_mass << ','
      << ev.dual_depot_std << ',' << ev.dual_depot_min << ',' << ev.dual_depot_l1 << ','
      << ev.dual_depot_l2 << ',' << ev.dual_depot_nonzero_pct << ','
      << ev.dual_depot_entropy << ',' << ev.dual_depot_top1_mass << ',' << ev.dual_depot_top2_mass << ','
      << (ev.lp_optimal ? 1 : 0) << ',' << ev.master_call_reason << ','
      << ev.dual_customer_spearman_prev << ',' << ev.dual_customer_cosine_prev << ','
      << ev.dual_customer_top10_jaccard_prev << ',' << ev.dual_customer_top20_jaccard_prev << ','
      << ev.dual_depot_spearman_prev << ',' << ev.dual_depot_cosine_prev << ','
      << ev.seg_dual_guided_calls << ',' << ev.seg_dual_guided_improvements << ','
      << ev.seg_dual_guided_mean_gain << ',' << ev.seg_conventional_calls << ','
      << ev.seg_conventional_improvements << ',' << ev.seg_conventional_mean_gain << ','
      << (ev.dual_guided_selected ? 1 : 0) << ',' << ev.destroy_operator_selected << ','
      << ev.destroy_operator_executed << ',' << ev.objective_before_destroy << ','
      << ev.objective_after_repair << ',' << ev.gain_after_repair_pct << ','
      << (ev.dual_gate_applicable ? 1 : 0) << ',' << (ev.dual_gate_passed ? 1 : 0) << ','
      << ev.dual_gate_density << ',' << ev.dual_gate_jaccard << ',' << ev.dual_gate_cosine << ','
      << ev.dual_gate_failure_reason << ','
      << (ev.context_gate_applicable ? 1 : 0) << ',' << (ev.context_gate_passed ? 1 : 0) << ','
      << ev.iterations_since_best << ',' << ev.seconds_since_best << ','
      << ev.context_gate_failure_reason << '\n';
  }
}

std::string etiqueta_val(const ExperimentRecord &r) {
  if (r.val_ok) {
    return "";
  }
  std::string t = " [";
  if (!r.val_r1) t += "R1 ";
  if (!r.val_r3) t += "R3 ";
  if (!r.val_r4) t += "R4 ";
  if (!r.val_r5) t += "R5 ";
  if (!r.val_r6) t += "R6 ";
  if (t.back() == ' ') t.back() = ']';
  else t += ']';
  return t;
}

double metric_or(const ExperimentRecord &r, const std::string &key, double fallback) {
  auto it = r.metricas.find(key);
  return it == r.metricas.end() ? fallback : it->second;
}

std::string label_or(const ExperimentRecord &r, const std::string &key,
                     const std::string &fallback) {
  auto it = r.etiquetas.find(key);
  return it == r.etiquetas.end() ? fallback : it->second;
}

} // namespace experiments
