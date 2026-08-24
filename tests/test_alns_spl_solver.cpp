#include "../src/alns/operadores.h"
#include "../src/alns/solver.h"
#include "../src/alns_spl/solver.h"
#include "../src/distancia.h"
#include "../src/parser.h"
#include "../src/solucion_inicial.h"
#include "../src/validador.h"

#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

using alns_spl::AlgoritmALNSSPL;
using alns_spl::ConfigALNSSPL;
using alns_spl::MasterBackendKind;
using alns_spl::VarianteALNSSPL;

static void check(bool cond, const std::string &msg) {
  if (!cond) {
    std::cerr << "[FAIL] " << msg << "\n";
    std::exit(1);
  }
  std::cout << "[OK]   " << msg << "\n";
}

static ConfigALNS config_alns_base() {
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
  cfg.max_iteraciones = 500;
  cfg.semilla = 42;
  return cfg;
}

int main(int argc, char *argv[]) {
  if (argc < 2) {
    std::cerr << "Uso: ./test_alns_spl_solver <instancia.dat>\n";
    return 1;
  }

  auto inst = leer_instancia(argv[1]);
  auto mat = construir_matriz_distancias(inst);
  auto sol_inicial = generar_solucion_inicial(inst, mat);

  std::vector<OperadorFn> destroyers = {
      random_removal, worst_removal, shaw_removal, route_removal, depot_closing,
  };
  std::vector<OperadorFn> repairers = {greedy_repair, regret2_repair};

  AlgoritmALNS a0_base(config_alns_base(), destroyers, repairers);
  auto res_a0 = a0_base.ejecutar(sol_inicial);
  auto val_a0 = validar_solucion(res_a0.mejor_estado, false);
  check(val_a0.factible, "ALNS base A0 mantiene una solucion valida para comparar");

  ConfigALNSSPL cfg_spl;
  cfg_spl.config_alns = config_alns_base();
  cfg_spl.config_master.backend = MasterBackendKind::HighsCli;
  cfg_spl.config_master.max_columnas_snapshot = 48;
  cfg_spl.config_master.max_nodos_busqueda = 200000;
  cfg_spl.variante = VarianteALNSSPL::A1;

  AlgoritmALNSSPL a1(cfg_spl, destroyers, repairers);
  auto res_a1 = a1.ejecutar(sol_inicial);
  auto val_a1 = validar_solucion(res_a1.mejor_estado, false);

  check(a1.nombre() == "ALNS-SPL-A1", "El solver expone un nombre compatible por variante");
  check(val_a1.factible, "A1 devuelve una solucion factible tras el master post-proceso");
  check(res_a1.costo_final <= res_a0.costo_final + 1e-9,
        "A1 no empeora el mejor costo obtenido por A0");

  ConfigALNSSPL cfg_a2 = cfg_spl;
  cfg_a2.variante = VarianteALNSSPL::A2;
  cfg_a2.master_periodo_iter = 50;
  cfg_a2.master_estancamiento_iter = 25;
  cfg_a2.reheat_factor = 0.4;
  cfg_a2.final_master_time_limit_multiplier = 3.0;

  AlgoritmALNSSPL a2(cfg_a2, destroyers, repairers);
  auto res_a2 = a2.ejecutar(sol_inicial);
  auto val_a2 = validar_solucion(res_a2.mejor_estado, false);
  const auto &stats_a2 = a2.ultima_ejecucion_stats();

  check(a2.nombre() == "ALNS-SPL-A2", "La variante A2 expone el nombre esperado");
  check(val_a2.factible, "A2 devuelve una solucion factible tras reinyeccion y pase final");
  check(stats_a2.master_invocations_durante_busqueda > 0,
        "A2 invoca el master durante la busqueda");
  check(stats_a2.master_invocations_por_periodo > 0,
        "A2 activa al menos un trigger periodico del master");
  check(stats_a2.final_master_invocado,
        "A2 ejecuta un pase final del master al terminar la busqueda");
  check(stats_a2.final_master_time_limit_seg >=
            cfg_a2.config_master.highs_time_limit_seg * cfg_a2.final_master_time_limit_multiplier - 1e-9,
        "A2 usa un mayor presupuesto en el pase final del master");
  check(res_a2.costo_final <= res_a0.costo_final + 1e-9,
        "A2 no empeora el mejor costo obtenido por A0");

  ConfigALNSSPL cfg_a3 = cfg_a2;
  cfg_a3.variante = VarianteALNSSPL::A3;
  cfg_a3.config_alns.max_iteraciones = 1000;
  cfg_a3.depot_dual_eta = 5.0;
  cfg_a3.depot_dual_activation_stagnation = 20;
  cfg_a3.pool_max_columnas = 18;
  cfg_a3.pool_prune_fraction = 0.20;

  AlgoritmALNSSPL a3(cfg_a3, destroyers, repairers);
  auto res_a3 = a3.ejecutar(sol_inicial);
  auto val_a3 = validar_solucion(res_a3.mejor_estado, false);
  const auto &stats_a3 = a3.ultima_ejecucion_stats();

  check(a3.nombre() == "ALNS-SPL-A3", "La variante A3 expone el nombre esperado");
  check(val_a3.factible, "A3 devuelve una solucion factible con guidance dual");
  check(stats_a3.duales_disponibles,
        "A3 deja duales disponibles tras resolver la relajacion LP del master");
  check(stats_a3.dual_guided_fallback_calls > 0,
        "El operador dual-guided usa fallback antes de contar con duales");
  check(stats_a3.dual_guided_active_calls > 0,
        "El operador dual-guided prioriza clientes cuando ya existen duales");
  check(stats_a3.dual_guided_operator_usos > 0,
        "La ruleta adaptativa llega a seleccionar el operador dual-guided");
  check(stats_a3.dual_guided_operator_weight > 0.0,
        "El peso adaptativo final del operador dual-guided queda observable");
  check(stats_a3.dual_depot_gated_skips > 0,
        "El operador dual de depositos queda bloqueado antes de la condicion de estancamiento");
  check(stats_a3.dual_depot_active_calls > 0,
        "El operador dual de depositos se activa cuando ya existe estancamiento suficiente");
  check(stats_a3.dual_depot_operator_usos > 0,
        "La ruleta adaptativa llega a seleccionar el operador dual de depositos");
  check(stats_a3.dual_depot_operator_weight > 0.0,
        "El peso adaptativo final del operador dual de depositos queda observable");
  check(stats_a3.pool_prunings > 0,
        "A3 activa poda del pool cuando se excede el maximo de columnas");
  check(stats_a3.pool_columns_removed > 0,
        "La poda del pool elimina columnas debiles");
  check(stats_a3.pool_used_dual_pruning,
        "La poda del pool usa costo reducido corregido cuando ya existen duales");

  std::cout << "\n[ALNS-SPL SOLVER OK] Todos los checks pasaron.\n";
  return 0;
}
