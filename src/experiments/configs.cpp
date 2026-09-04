#include "shared.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace experiments {

std::map<std::string, double> leer_bks(const std::string &ruta_csv) {
  std::map<std::string, double> bks;
  std::ifstream f(ruta_csv);
  if (!f.is_open()) {
    return bks;
  }
  std::string linea;
  std::getline(f, linea);
  while (std::getline(f, linea)) {
    if (linea.empty() || linea[0] == '#') {
      continue;
    }
    if (!linea.empty() && linea.back() == '\r') {
      linea.pop_back();
    }
    std::istringstream ss(linea);
    std::string archivo;
    double valor = 0.0;
    if (std::getline(ss, archivo, ',') && ss >> valor) {
      bks[archivo] = valor;
    }
  }
  return bks;
}

void descomponer_costo(const EstadoLRP &e, double &cd, double &cr) {
  cd = 0.0;
  cr = 0.0;
  const InstanciaLRP &inst = *e.datos;
  const Matriz &mat = *e.matriz;
  for (int dep_id : e.depositos_abiertos) {
    const auto &dep = inst.depositos[dep_id - inst.num_clientes - 1];
    cd += dep.costo_apertura;
  }
  for (const auto &[dep_id, lista] : e.rutas) {
    int idx_dep = dep_id - 1;
    for (const auto &r : lista) {
      if (r.clientes.empty()) {
        continue;
      }
      cr += inst.F;
      cr += mat[idx_dep][r.clientes.front() - 1];
      for (int i = 0; i + 1 < static_cast<int>(r.clientes.size()); ++i) {
        cr += mat[r.clientes[i] - 1][r.clientes[i + 1] - 1];
      }
      cr += mat[r.clientes.back() - 1][idx_dep];
    }
  }
}

ConfigALNS config_alns_base() {
  ConfigALNS cfg;
  cfg.temperatura_inicial = 50000.0;
  cfg.temperatura_final = 1.0;
  cfg.factor_enfriamiento = 0.998;
  cfg.factor_reaccion = 0.1;
  cfg.segmento = 100;
  cfg.sigma1 = 33.0;
  cfg.sigma2 = 9.0;
  cfg.sigma3 = 13.0;
  cfg.sigma4 = 1.0;
  cfg.stopping_mode = ALNSStoppingMode::WallTime;
  cfg.max_iteraciones = 1000000;
  cfg.time_limit_sec = 30.0;
  cfg.checkpoint_seconds = {1.0, 5.0, 10.0, 30.0, 60.0, 90.0};
  cfg.semilla = 42;
  return cfg;
}

std::vector<OperadorFn> destroyers_base() {
  return {random_removal, worst_removal, shaw_removal, route_removal, depot_closing};
}

std::vector<OperadorFn> repairers_base() {
  return {greedy_repair, regret2_repair};
}

alns_spl::ConfigALNSSPL config_spl_base(alns_spl::VarianteALNSSPL variante) {
  alns_spl::ConfigALNSSPL cfg;
  cfg.config_alns = config_alns_base();
  cfg.config_master.backend = alns_spl::MasterBackendKind::HighsCli;
  cfg.config_master.max_columnas_snapshot = 256;
  cfg.config_master.max_nodos_busqueda = 200000;
  cfg.config_master.highs_time_limit_seg = 5.0;
  cfg.config_master.highs_random_seed = 42;
  cfg.variante = variante;
  cfg.use_master_final = true;
  cfg.use_master_iterative = false;
  cfg.use_reinjection = false;
  cfg.use_reheat = false;
  cfg.use_dual_customer = false;
  cfg.use_dual_depot = false;
  cfg.use_reduced_cost_pruning = false;
  cfg.master_periodo_iter = 500;
  cfg.master_estancamiento_iter = 300;
  cfg.reheat_factor = 0.25;
  cfg.final_master_time_limit_multiplier = 6.0;
  cfg.dual_smoothing_beta = 0.5;
  cfg.depot_dual_eta = 0.5;
  cfg.depot_dual_activation_stagnation = 100;
  cfg.depot_dual_min_signal_abs = 1.0;
  cfg.depot_dual_min_nonzero_pct = 25.0;
  cfg.pool_max_columnas = 10000;
  cfg.pool_prune_fraction = 0.20;
  return cfg;
}

static alns_spl::ConfigALNSSPL config_spl_ablation(const std::string &label) {
  auto cfg = config_spl_base(alns_spl::VarianteALNSSPL::A3);
  auto a1_base = [&]() {
    auto out = cfg;
    out.variante = alns_spl::VarianteALNSSPL::A1;
    out.use_master_final = true;
    out.use_master_iterative = true;
    out.use_reinjection = false;
    out.use_reheat = false;
    out.use_dual_customer = false;
    out.use_dual_depot = false;
    out.use_dual_composite = false;
    out.use_reduced_cost_removal = false;
    out.use_reduced_cost_removal_weighted = false;
    out.use_dual_repair = false;
    out.use_reduced_cost_pruning = false;
    out.use_conditional_dual_depot_activation = false;
    out.force_gate_open = false;
    return out;
  };
  if (label == "A1") {
    cfg = a1_base();
  } else if (label == "A2") {
    cfg = a1_base();
    cfg.variante = alns_spl::VarianteALNSSPL::A2;
    cfg.use_reinjection = true;
    cfg.config_alns.max_iter_sin_mejora = 1000;
  } else if (label == "A2R") {
    cfg = a1_base();
    cfg.variante = alns_spl::VarianteALNSSPL::A2;
    cfg.use_reinjection = true;
    cfg.use_reheat = true;
  } else if (label == "A3C") {
    cfg = a1_base();
    cfg.variante = alns_spl::VarianteALNSSPL::A3;
    cfg.use_reinjection = true;
    cfg.use_reheat = true;
    cfg.use_dual_customer = true;
    cfg.require_lp_duals = true;
    cfg.config_alns.max_iter_sin_mejora = 1000;
    cfg.log_iteration_events = true;
  } else if (label == "A3D") {
    cfg = a1_base();
    cfg.variante = alns_spl::VarianteALNSSPL::A3;
    cfg.use_reinjection = true;
    cfg.use_reheat = true;
    cfg.use_dual_depot = true;
    cfg.require_lp_duals = true;
  } else if (label == "A3D*") {
    cfg = a1_base();
    cfg.variante = alns_spl::VarianteALNSSPL::A3;
    cfg.use_reinjection = true;
    cfg.use_reheat = true;
    cfg.use_dual_depot = true;
    cfg.use_conditional_dual_depot_activation = true;
    cfg.require_lp_duals = true;
  } else if (label == "A3D-g50") {
    cfg.use_master_final = true;
    cfg.use_master_iterative = true;
    cfg.use_reinjection = true;
    cfg.use_reheat = true;
    cfg.use_dual_depot = true;
    cfg.depot_dual_activation_stagnation = 50;
    cfg.require_lp_duals = true;
  } else if (label == "A3D-dec") {
    cfg.use_master_final = true;
    cfg.use_master_iterative = true;
    cfg.use_reinjection = true;
    cfg.use_reheat = true;
    cfg.use_dual_depot = true;
    cfg.use_conditional_dual_depot_activation = true;
    cfg.depot_dual_activation_stagnation = 100;
    cfg.require_lp_duals = true;
  } else if (label == "A3D-nogate") {
    cfg.use_master_final = true;
    cfg.use_master_iterative = true;
    cfg.use_reinjection = true;
    cfg.use_reheat = true;
    cfg.use_dual_depot = true;
    cfg.force_gate_open = true;
    cfg.require_lp_duals = true;
  } else if (label == "A3D-e25") {
    cfg.use_master_final = true;
    cfg.use_master_iterative = true;
    cfg.use_reinjection = true;
    cfg.use_reheat = true;
    cfg.use_dual_depot = true;
    cfg.use_conditional_dual_depot_activation = true;
    cfg.depot_dual_activation_stagnation = 100;
    cfg.depot_dual_eta = 0.25;
    cfg.require_lp_duals = true;
  } else if (label == "A3D-e50") {
    cfg.use_master_final = true;
    cfg.use_master_iterative = true;
    cfg.use_reinjection = true;
    cfg.use_reheat = true;
    cfg.use_dual_depot = true;
    cfg.use_conditional_dual_depot_activation = true;
    cfg.depot_dual_activation_stagnation = 100;
    cfg.depot_dual_eta = 0.50;
    cfg.require_lp_duals = true;
  } else if (label == "A3D-e75") {
    cfg.use_master_final = true;
    cfg.use_master_iterative = true;
    cfg.use_reinjection = true;
    cfg.use_reheat = true;
    cfg.use_dual_depot = true;
    cfg.use_conditional_dual_depot_activation = true;
    cfg.depot_dual_activation_stagnation = 100;
    cfg.depot_dual_eta = 0.75;
    cfg.require_lp_duals = true;
  } else if (label == "A3D-e100") {
    cfg.use_master_final = true;
    cfg.use_master_iterative = true;
    cfg.use_reinjection = true;
    cfg.use_reheat = true;
    cfg.use_dual_depot = true;
    cfg.use_conditional_dual_depot_activation = true;
    cfg.depot_dual_activation_stagnation = 100;
    cfg.depot_dual_eta = 1.00;
    cfg.require_lp_duals = true;
    cfg.config_alns.max_iter_sin_mejora = 1000;
    cfg.log_iteration_events = true;
  } else if (label == "A3D-EMA") {
    cfg = a1_base();
    cfg.variante = alns_spl::VarianteALNSSPL::A3;
    cfg.use_reinjection = true;
    cfg.use_reheat = true;
    cfg.use_dual_depot = true;
    cfg.use_conditional_dual_depot_activation = true;
    cfg.depot_dual_activation_stagnation = 100;
    cfg.depot_dual_eta = 1.00;
    cfg.use_depot_dual_ema_scoring = true;
    cfg.depot_dual_ema_beta = 0.3;
    cfg.require_lp_duals = true;
    cfg.config_alns.max_iter_sin_mejora = 1000;
    cfg.log_iteration_events = true;
  } else if (label == "A3D-CTX") {
    cfg = a1_base();
    cfg.variante = alns_spl::VarianteALNSSPL::A3;
    cfg.use_reinjection = true;
    cfg.use_reheat = true;
    cfg.use_dual_depot = true;
    cfg.use_conditional_dual_depot_activation = true;
    cfg.depot_dual_activation_stagnation = 100;
    cfg.depot_dual_eta = 1.00;
    cfg.use_depot_dual_context_gate = true;
    cfg.require_lp_duals = true;
    cfg.config_alns.max_iter_sin_mejora = 1000;
    cfg.log_iteration_events = true;
  } else if (label == "A2+Depot") {
    cfg.use_master_final = true;
    cfg.use_master_iterative = true;
    cfg.use_reinjection = false;
    cfg.use_reheat = false;
    cfg.use_dual_customer = false;
    cfg.use_dual_depot = true;
    cfg.use_conditional_dual_depot_activation = true;
    cfg.depot_dual_activation_stagnation = 100;
    cfg.depot_dual_eta = 1.00;
  } else if (label == "A3X") {
    cfg.use_master_final = true;
    cfg.use_master_iterative = true;
    cfg.use_reinjection = true;
    cfg.use_reheat = true;
    cfg.use_dual_customer = false;
    cfg.use_dual_depot = false;
    cfg.use_dual_composite = true;
    cfg.composite_alpha = 0.5;
    cfg.composite_beta = 0.3;
    cfg.composite_gamma = 0.2;
  } else if (label == "A3X-Depot") {
    cfg.use_master_final = true;
    cfg.use_master_iterative = true;
    cfg.use_reinjection = true;
    cfg.use_reheat = true;
    cfg.use_dual_customer = false;
    cfg.use_dual_depot = false;
    cfg.use_dual_composite = true;
    cfg.composite_alpha = 0.3;
    cfg.composite_beta = 0.5;
    cfg.composite_gamma = 0.2;
  } else if (label == "A3X-NoDmnd") {
    cfg.use_master_final = true;
    cfg.use_master_iterative = true;
    cfg.use_reinjection = true;
    cfg.use_reheat = true;
    cfg.use_dual_customer = false;
    cfg.use_dual_depot = false;
    cfg.use_dual_composite = true;
    cfg.composite_alpha = 0.5;
    cfg.composite_beta = 0.5;
    cfg.composite_gamma = 0.0;
  } else if (label == "A3X-PiOnly") {
    cfg.use_master_final = true;
    cfg.use_master_iterative = true;
    cfg.use_reinjection = true;
    cfg.use_reheat = true;
    cfg.use_dual_customer = false;
    cfg.use_dual_depot = false;
    cfg.use_dual_composite = true;
    cfg.composite_alpha = 1.0;
    cfg.composite_beta = 0.0;
    cfg.composite_gamma = 0.0;
  } else if (label == "A3X-RC") {
    cfg.use_master_final = true;
    cfg.use_master_iterative = true;
    cfg.use_reinjection = true;
    cfg.use_reheat = true;
    cfg.use_dual_customer = false;
    cfg.use_dual_depot = false;
    cfg.use_dual_composite = false;
    cfg.use_reduced_cost_removal = true;
  } else if (label == "A3X-RC2") {
    cfg.use_master_final = true;
    cfg.use_master_iterative = true;
    cfg.use_reinjection = true;
    cfg.use_reheat = true;
    cfg.use_dual_customer = false;
    cfg.use_dual_depot = false;
    cfg.use_dual_composite = false;
    cfg.use_reduced_cost_removal = false;
    cfg.use_reduced_cost_removal_weighted = true;
  } else if (label == "A2-DR-01") {
    cfg.use_master_final = true;
    cfg.use_master_iterative = true;
    cfg.use_reinjection = true;
    cfg.use_reheat = false;
    cfg.use_dual_repair = true;
    cfg.dual_repair_lambda = 0.1;
  } else if (label == "A2-DR-03") {
    cfg.use_master_final = true;
    cfg.use_master_iterative = true;
    cfg.use_reinjection = true;
    cfg.use_reheat = false;
    cfg.use_dual_repair = true;
    cfg.dual_repair_lambda = 0.3;
  } else if (label == "A2-DR-05") {
    cfg.use_master_final = true;
    cfg.use_master_iterative = true;
    cfg.use_reinjection = true;
    cfg.use_reheat = false;
    cfg.use_dual_repair = true;
    cfg.dual_repair_lambda = 0.5;
  } else if (label == "A2-DR-07") {
    cfg.use_master_final = true;
    cfg.use_master_iterative = true;
    cfg.use_reinjection = true;
    cfg.use_reheat = false;
    cfg.use_dual_repair = true;
    cfg.dual_repair_lambda = 0.7;
  } else if (label == "A3CD") {
    cfg.use_master_final = true;
    cfg.use_master_iterative = true;
    cfg.use_reinjection = true;
    cfg.use_reheat = true;
    cfg.use_dual_customer = true;
    cfg.use_dual_depot = true;
    cfg.use_reduced_cost_pruning = true;
  } else if (label == "A3C-pilot") {
    cfg = a1_base();
    cfg.variante = alns_spl::VarianteALNSSPL::A3;
    cfg.use_reinjection = true;
    cfg.use_reheat = true;
    cfg.use_dual_customer = true;
    cfg.require_lp_duals = true;
    cfg.use_shadow_gate_logging = true;
    cfg.log_iteration_events = true;
    cfg.stabilized_customer_density_threshold = 0.17;
    cfg.stabilized_customer_jaccard_threshold = 0.0;
  } else if (label == "A3D-e100-pilot") {
    cfg = a1_base();
    cfg.variante = alns_spl::VarianteALNSSPL::A3;
    cfg.use_reinjection = true;
    cfg.use_reheat = true;
    cfg.use_dual_depot = true;
    cfg.use_conditional_dual_depot_activation = true;
    cfg.depot_dual_activation_stagnation = 100;
    cfg.depot_dual_eta = 1.00;
    cfg.require_lp_duals = true;
    cfg.use_shadow_gate_logging = true;
    cfg.log_iteration_events = true;
    cfg.stabilized_depot_cosine_threshold = 0.0;
  } else if (label == "A3C-S") {
    cfg = a1_base();
    cfg.variante = alns_spl::VarianteALNSSPL::A3;
    cfg.use_reinjection = true;
    cfg.use_reheat = true;
    cfg.use_dual_customer = true;
    cfg.use_stabilized_customer_dual = true;
    cfg.use_shadow_gate_logging = true;
    cfg.require_lp_duals = true;
    cfg.stabilized_customer_density_threshold = 0.89;
    cfg.stabilized_customer_jaccard_threshold = 0.54;
    cfg.config_alns.max_iter_sin_mejora = 1000;
    cfg.log_iteration_events = true;
  } else if (label == "A3D-S") {
    cfg = a1_base();
    cfg.variante = alns_spl::VarianteALNSSPL::A3;
    cfg.use_reinjection = true;
    cfg.use_reheat = true;
    cfg.use_dual_depot = true;
    cfg.use_depot_dual_ema_scoring   = true;
    cfg.use_depot_dual_temporal_gate = true;
    cfg.use_shadow_gate_logging = true;
    cfg.use_conditional_dual_depot_activation = true;
    cfg.depot_dual_activation_stagnation = 100;
    cfg.depot_dual_eta = 1.00;
    cfg.require_lp_duals = true;
    cfg.config_alns.max_iter_sin_mejora = 1000;
    cfg.log_iteration_events = true;
  }
  return cfg;
}

static ExperimentRecipe spl_recipe(const std::string &modo, const std::string &etiqueta,
                                   const std::string &settings) {
  return {modo, etiqueta, "ALNS-SPL", [etiqueta](int, int, int seed, double time_limit_sec) {
            auto cfg = config_spl_ablation(etiqueta);
            cfg.config_alns.semilla = seed;
            cfg.config_master.highs_random_seed = seed;
            if (time_limit_sec > 0.0) {
              cfg.config_alns.time_limit_sec = time_limit_sec;
            }
            return std::make_unique<alns_spl::AlgoritmALNSSPL>(cfg, destroyers_base(), repairers_base());
          }, settings};
}

std::vector<ExperimentRecipe> recipes_benchmark() {
  return {
       {"a0", "A0", "ALNS", [](int, int, int seed, double time_limit_sec) {
         auto cfg = config_alns_base();
         cfg.semilla = seed;
         if (time_limit_sec > 0.0) {
           cfg.time_limit_sec = time_limit_sec;
         }
         return std::make_unique<AlgoritmALNS>(cfg, destroyers_base(), repairers_base());
       }, "stop=wall_time;time_limit_sec=30"},
      spl_recipe("a1", "A1", "stop=wall_time;time_limit_sec=30;master_final=1;master_iterative=1;reinjection=0;reheat=0;dual_customer=0;dual_depot=0;reduced_cost_pruning=0"),
      spl_recipe("a2", "A2", "stop=wall_time;time_limit_sec=90;master_final=1;master_iterative=1;reinjection=1;reheat=0;dual_customer=0;dual_depot=0;reduced_cost_pruning=0"),
      spl_recipe("a2r", "A2R", "stop=wall_time;time_limit_sec=30;master_final=1;master_iterative=1;reinjection=1;reheat=1;dual_customer=0;dual_depot=0;reduced_cost_pruning=0"),
      spl_recipe("a3c", "A3C", "stop=wall_time;time_limit_sec=90;master_final=1;master_iterative=1;reinjection=1;reheat=1;dual_customer=1;dual_depot=0;reduced_cost_pruning=0"),
      spl_recipe("a3d", "A3D", "stop=wall_time;time_limit_sec=30;master_final=1;master_iterative=1;reinjection=1;reheat=1;dual_customer=0;dual_depot=1;reduced_cost_pruning=0"),
      spl_recipe("a3dstar", "A3D*", "stop=wall_time;time_limit_sec=30;master_final=1;master_iterative=1;reinjection=1;reheat=1;dual_customer=0;dual_depot=1;conditional_dual_depot=1;reduced_cost_pruning=0"),
      spl_recipe("a3d_gate50", "A3D-g50", "stop=wall_time;time_limit_sec=30;master_final=1;master_iterative=1;reinjection=1;reheat=1;dual_customer=0;dual_depot=1;depot_gate=50;reduced_cost_pruning=0"),
      spl_recipe("a3d_desacoplado", "A3D-dec", "stop=wall_time;time_limit_sec=30;master_final=1;master_iterative=1;reinjection=1;reheat=1;dual_customer=0;dual_depot=1;conditional_dual_depot=1;depot_gate=100;master_stagnation=300;reduced_cost_pruning=0"),
      spl_recipe("a3d_nogate", "A3D-nogate", "stop=wall_time;time_limit_sec=30;master_final=1;master_iterative=1;reinjection=1;reheat=1;dual_customer=0;dual_depot=1;force_gate_open=1;reduced_cost_pruning=0"),
      spl_recipe("a3d_eta25", "A3D-e25", "stop=wall_time;time_limit_sec=30;master_final=1;master_iterative=1;reinjection=1;reheat=1;dual_customer=0;dual_depot=1;conditional_dual_depot=1;depot_gate=100;depot_dual_eta=0.25;reduced_cost_pruning=0"),
      spl_recipe("a3d_eta50", "A3D-e50", "stop=wall_time;time_limit_sec=30;master_final=1;master_iterative=1;reinjection=1;reheat=1;dual_customer=0;dual_depot=1;conditional_dual_depot=1;depot_gate=100;depot_dual_eta=0.50;reduced_cost_pruning=0"),
      spl_recipe("a3d_eta75", "A3D-e75", "stop=wall_time;time_limit_sec=30;master_final=1;master_iterative=1;reinjection=1;reheat=1;dual_customer=0;dual_depot=1;conditional_dual_depot=1;depot_gate=100;depot_dual_eta=0.75;reduced_cost_pruning=0"),
      spl_recipe("a3d_eta100", "A3D-e100", "stop=wall_time;time_limit_sec=90;master_final=1;master_iterative=1;reinjection=1;reheat=1;dual_customer=0;dual_depot=1;conditional_dual_depot=1;depot_gate=100;depot_dual_eta=1.00;reduced_cost_pruning=0"),
      spl_recipe("a2_plus_depot", "A2+Depot", "stop=wall_time;time_limit_sec=30;master_final=1;master_iterative=1;reinjection=0;reheat=0;dual_customer=0;dual_depot=1;conditional_dual_depot=1;depot_gate=100;depot_dual_eta=1.00;reduced_cost_pruning=0"),
      spl_recipe("a3x", "A3X", "stop=wall_time;time_limit_sec=30;master_final=1;master_iterative=1;reinjection=1;reheat=1;dual_customer=0;dual_depot=0;dual_composite=1;composite_alpha=0.50;composite_beta=0.30;composite_gamma=0.20;reduced_cost_pruning=0"),
      spl_recipe("a3x_depot", "A3X-Depot", "stop=wall_time;time_limit_sec=30;master_final=1;master_iterative=1;reinjection=1;reheat=1;dual_customer=0;dual_depot=0;dual_composite=1;composite_alpha=0.30;composite_beta=0.50;composite_gamma=0.20;reduced_cost_pruning=0"),
      spl_recipe("a3x_nodmnd", "A3X-NoDmnd", "stop=wall_time;time_limit_sec=30;master_final=1;master_iterative=1;reinjection=1;reheat=1;dual_customer=0;dual_depot=0;dual_composite=1;composite_alpha=0.50;composite_beta=0.50;composite_gamma=0.00;reduced_cost_pruning=0"),
      spl_recipe("a3x_pi_only", "A3X-PiOnly", "stop=wall_time;time_limit_sec=30;master_final=1;master_iterative=1;reinjection=1;reheat=1;dual_customer=0;dual_depot=0;dual_composite=1;composite_alpha=1.00;composite_beta=0.00;composite_gamma=0.00;reduced_cost_pruning=0"),
      spl_recipe("a3x_rc", "A3X-RC", "stop=wall_time;time_limit_sec=30;master_final=1;master_iterative=1;reinjection=1;reheat=1;dual_customer=0;dual_depot=0;reduced_cost_removal=1;reduced_cost_pruning=0"),
      spl_recipe("a3x_rc2", "A3X-RC2", "stop=wall_time;time_limit_sec=30;master_final=1;master_iterative=1;reinjection=1;reheat=1;dual_customer=0;dual_depot=0;reduced_cost_removal_weighted=1;reduced_cost_pruning=0"),
      spl_recipe("a2_dr_01", "A2-DR-01", "stop=wall_time;time_limit_sec=30;master_final=1;master_iterative=1;reinjection=1;reheat=0;dual_repair=1;dual_repair_lambda=0.10;reduced_cost_pruning=0"),
      spl_recipe("a2_dr_03", "A2-DR-03", "stop=wall_time;time_limit_sec=30;master_final=1;master_iterative=1;reinjection=1;reheat=0;dual_repair=1;dual_repair_lambda=0.30;reduced_cost_pruning=0"),
      spl_recipe("a2_dr_05", "A2-DR-05", "stop=wall_time;time_limit_sec=30;master_final=1;master_iterative=1;reinjection=1;reheat=0;dual_repair=1;dual_repair_lambda=0.50;reduced_cost_pruning=0"),
      spl_recipe("a2_dr_07", "A2-DR-07", "stop=wall_time;time_limit_sec=30;master_final=1;master_iterative=1;reinjection=1;reheat=0;dual_repair=1;dual_repair_lambda=0.70;reduced_cost_pruning=0"),
      spl_recipe("a3cd", "A3CD", "stop=wall_time;time_limit_sec=30;master_final=1;master_iterative=1;reinjection=1;reheat=1;dual_customer=1;dual_depot=1;reduced_cost_pruning=1"),
      spl_recipe("a3c_pilot", "A3C-pilot", "stop=wall_time;time_limit_sec=30;master_final=1;master_iterative=1;reinjection=1;reheat=1;dual_customer=1;dual_depot=0;shadow_gate=1;log_iter=1"),
      spl_recipe("a3de100_pilot", "A3D-e100-pilot", "stop=wall_time;time_limit_sec=30;master_final=1;master_iterative=1;reinjection=1;reheat=1;dual_customer=0;dual_depot=1;conditional_dual_depot=1;depot_gate=100;depot_dual_eta=1.00;shadow_gate=1;log_iter=1"),
      spl_recipe("a3cs", "A3C-S", "stop=wall_time;time_limit_sec=90;master_final=1;master_iterative=1;reinjection=1;reheat=1;dual_customer=1;dual_depot=0;stabilized_customer=1;customer_density=0.89;customer_jaccard=0.54"),
      spl_recipe("a3ds", "A3D-S", "stop=wall_time;time_limit_sec=90;master_final=1;master_iterative=1;reinjection=1;reheat=1;dual_customer=0;dual_depot=1;conditional_dual_depot=1;depot_gate=100;depot_dual_eta=1.00;stabilized_depot=1;depot_ema_beta=0.30"),
      spl_recipe("a3d_ema", "A3D-EMA", "stop=wall_time;time_limit_sec=60;master_final=1;master_iterative=1;reinjection=1;reheat=1;dual_customer=0;dual_depot=1;conditional_dual_depot=1;depot_gate=100;depot_dual_eta=1.00;depot_dual_ema=1;depot_ema_beta=0.30;log_iter=1"),
      spl_recipe("a3d_ctx", "A3D-CTX", "stop=wall_time;time_limit_sec=60;master_final=1;master_iterative=1;reinjection=1;reheat=1;dual_customer=0;dual_depot=1;conditional_dual_depot=1;depot_gate=100;depot_dual_eta=1.00;depot_dual_ctx=1;log_iter=1"),
      {"mapm", "MA|PM", "MA|PM", [](int n, int m, int seed, double) {
         return std::make_unique<AlgoritmMAPM>(config_por_defecto(n, m, seed));
       }, "config=default"},
  };
}

std::vector<int> benchmark_seeds() {
  return {11, 23, 37};
}

BenchmarkProfile benchmark_profile_por_defecto() {
  return {"small_test", 30.0, {11, 23, 37}};
}

BenchmarkProfile leer_benchmark_profile(const fs::path &path) {
  BenchmarkProfile prof = benchmark_profile_por_defecto();
  prof.name = path.stem().string();
  std::ifstream f(path);
  if (!f.is_open()) {
    throw std::runtime_error("No se pudo abrir el perfil: " + path.string());
  }
  auto trim = [](std::string s) -> std::string {
    auto not_space = [](unsigned char c) { return !std::isspace(c); };
    auto b = std::find_if(s.begin(), s.end(), not_space);
    auto e = std::find_if(s.rbegin(), s.rend(), not_space).base();
    return (b < e) ? std::string(b, e) : std::string{};
  };
  std::string linea;
  while (std::getline(f, linea)) {
    if (!linea.empty() && linea.back() == '\r') {
      linea.pop_back();
    }
    auto hash = linea.find('#');
    if (hash != std::string::npos) {
      linea = linea.substr(0, hash);
    }
    linea = trim(linea);
    if (linea.empty()) {
      continue;
    }
    auto eq = linea.find('=');
    if (eq == std::string::npos) {
      continue;
    }
    const std::string key = trim(linea.substr(0, eq));
    const std::string val = trim(linea.substr(eq + 1));
    if (key == "time_limit_sec") {
      prof.time_limit_sec = std::stod(val);
    } else if (key == "seeds") {
      prof.seeds.clear();
      std::istringstream ss(val);
      std::string tok;
      while (std::getline(ss, tok, ',')) {
        tok = trim(tok);
        if (!tok.empty()) {
          prof.seeds.push_back(std::stoi(tok));
        }
      }
    }
  }
  return prof;
}

std::vector<ExperimentRecipe> seleccionar_recipes(const std::string &modo) {
  const auto all = recipes_benchmark();
  if (modo == "suite" || modo == "all") {
    return all;
  }
  if (modo == "pilot_shadow") {
    std::vector<ExperimentRecipe> pilot;
    for (const auto &r : all) {
      if (r.modo == "a3c_pilot" || r.modo == "a3de100_pilot") {
        pilot.push_back(r);
      }
    }
    return pilot;
  }
  if (modo == "pilot_shadow_a3d") {
    std::vector<ExperimentRecipe> pilot;
    for (const auto &r : all) {
      if (r.modo == "a3de100_pilot") {
        pilot.push_back(r);
      }
    }
    return pilot;
  }
  if (modo == "focus_dual_s") {
    return {all[4], all[13], all[27], all[28]};
  }
  if (modo == "screening_dual_5") {
    return {all[0], all[4], all[27], all[13], all[28]};
  }
  if (modo == "ablation") {
    return {all[0], all[1], all[2], all[3], all[4], all[5], all[8], all[10]};
  }
  if (modo == "main_ablation") {
    return {all[0], all[2], all[4], all[27], all[13], all[28]};
  }
  if (modo == "depotfix") {
    return {all[0], all[2], all[3], all[5], all[6], all[7], all[8], all[9], all[10], all[11]};
  }
  if (modo == "eta_sweep") {
    return {all[8], all[10], all[11], all[12], all[13]};
  }
  if (modo == "eta_top") {
    return {all[12], all[13]};
  }
  if (modo == "a2_depot") {
    return {all[2], all[14]};
  }
  if (modo == "composite_sweep") {
    return {all[4], all[15], all[16], all[17], all[18]};
  }
  if (modo == "reduced_cost_screen") {
    return {all[2], all[4], all[19]};
  }
  if (modo == "reduced_cost_screen2") {
    return {all[2], all[4], all[19], all[20]};
  }
  if (modo == "dual_repair_sweep") {
    return {all[2], all[4], all[21], all[22], all[23], all[24]};
  }
  if (modo == "a2_dr_compare") {
    return {all[2], all[22]};
  }
  if (modo == "screening") {
    return {all[0], all[1], all[2], all[3], all[8], all[10]};
  }
  if (modo == "smoke_metrics_1h") {
    std::vector<ExperimentRecipe> out;
    for (const auto &r : all) {
      if (r.modo == "a3d_eta100" || r.modo == "a3d_ema" || r.modo == "a3d_ctx") {
        out.push_back(r);
      }
    }
    return out;
  }
  if (modo == "screening_ctx_8x5_120s") {
    std::vector<ExperimentRecipe> out;
    for (const auto &r : all) {
      if (r.modo == "a3d_eta100" || r.modo == "a3d_ctx") {
        out.push_back(r);
      }
    }
    return out;
  }
  if (modo == "ambos") {
    return {all[0], all[26]};
  }
  if (modo == "alns") {
    return {all[0]};
  }
  if (modo == "graficos") {
    return {all[0], all[26]};
  }
  std::vector<ExperimentRecipe> out;
  for (const auto &r : all) {
    if (r.modo == modo) {
      out.push_back(r);
    }
  }
  return out;
}

} // namespace experiments
