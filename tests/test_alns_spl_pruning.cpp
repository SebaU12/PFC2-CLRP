#include "../src/alns_spl/pool.h"
#include "../src/distancia.h"
#include "../src/parser.h"
#include "../src/solucion_inicial.h"

#include <cstdlib>
#include <iostream>
#include <string>

using alns_spl::RoutePool;
using alns_spl::RoutePoolExtractStats;
using alns_spl::RoutePoolPruneConfig;
using alns_spl::RoutePoolPruneStats;
using alns_spl::build_route_column;
using alns_spl::build_route_key;

static void check(bool cond, const std::string &msg) {
  if (!cond) {
    std::cerr << "[FAIL] " << msg << "\n";
    std::exit(1);
  }
  std::cout << "[OK]   " << msg << "\n";
}

int main(int argc, char *argv[]) {
  if (argc < 2) {
    std::cerr << "Uso: ./test_alns_spl_pruning <instancia.dat>\n";
    return 1;
  }

  auto inst = leer_instancia(argv[1]);
  auto mat = construir_matriz_distancias(inst);
  auto sol = generar_solucion_inicial(inst, mat);

  RoutePool pool;
  RoutePoolExtractStats stats = pool.insertar_desde_estado(sol);
  check(stats.inserted > 0, "El pool inicial para pruning contiene columnas factibles");

  const int dep_a = inst.depositos.front().id;
  const int dep_b = inst.depositos.back().id;
  pool.insertar_ruta(Ruta(dep_a, {1}), inst, mat);
  if (inst.num_clientes >= 2) pool.insertar_ruta(Ruta(dep_a, {2}), inst, mat);
  if (inst.num_clientes >= 3) pool.insertar_ruta(Ruta(dep_b, {3}), inst, mat);
  if (inst.num_clientes >= 4) pool.insertar_ruta(Ruta(dep_b, {4}), inst, mat);

  RoutePoolPruneConfig fallback_cfg;
  fallback_cfg.max_columnas = 3;
  fallback_cfg.fraccion_prune = 0.5;
  fallback_cfg.protected_best_keys = {build_route_key(dep_a, {1})};
  RoutePoolPruneStats fallback = pool.podar(fallback_cfg);
  check(fallback.pruned, "El pool aplica poda fallback cuando excede el maximo sin duales");
  check(!fallback.used_duals, "La primera poda usa la regla fallback antes de tener duales");
  check(pool.size() <= fallback_cfg.max_columnas, "La poda fallback respeta el maximo de columnas");
  check(pool.contiene_clave(build_route_key(dep_a, {1})),
        "La poda fallback protege columnas marcadas como s_best");

  RoutePool dual_pool;
  dual_pool.insertar_desde_estado(sol);
  dual_pool.insertar_ruta(Ruta(dep_a, {1}), inst, mat);
  if (inst.num_clientes >= 2) dual_pool.insertar_ruta(Ruta(dep_a, {2}), inst, mat);
  if (inst.num_clientes >= 3) dual_pool.insertar_ruta(Ruta(dep_b, {3}), inst, mat);
  if (inst.num_clientes >= 4) dual_pool.insertar_ruta(Ruta(dep_b, {4}), inst, mat);

  RoutePoolPruneConfig dual_cfg;
  dual_cfg.max_columnas = 3;
  dual_cfg.fraccion_prune = 0.5;
  dual_cfg.customer_duals.assign(inst.num_clientes + 1, 0.0);
  dual_cfg.depot_duals.assign(inst.num_clientes + inst.num_depositos + 1, 0.0);
  dual_cfg.customer_duals[1] = 1000.0;
  dual_cfg.depot_duals[dep_a] = -500.0;
  dual_cfg.protected_best_keys = {build_route_key(dep_a, {1})};
  if (inst.num_clientes >= 3) {
    dual_cfg.protected_master_keys = {build_route_key(dep_b, {3})};
  }
  RoutePoolPruneStats dual = dual_pool.podar(dual_cfg);
  check(dual.pruned, "La poda por costo reducido se activa cuando hay duales");
  check(dual.used_duals, "La poda con duales usa costo reducido corregido");
  check(dual_pool.size() <= dual_cfg.max_columnas, "La poda con duales respeta el maximo de columnas");
  check(dual_pool.contiene_clave(build_route_key(dep_a, {1})),
        "La poda con duales protege columnas de s_best");
  if (inst.num_clientes >= 3) {
    check(dual_pool.contiene_clave(build_route_key(dep_b, {3})),
          "La poda con duales protege columnas de la ultima solucion del master");
  }

  std::cout << "\n[ALNS-SPL PRUNING OK] Todos los checks pasaron.\n";
  return 0;
}
