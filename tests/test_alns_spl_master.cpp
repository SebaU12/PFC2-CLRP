#include "../src/alns_spl/master.h"
#include "../src/alns_spl/pool.h"
#include "../src/distancia.h"
#include "../src/parser.h"
#include "../src/solucion_inicial.h"
#include "../src/validador.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

using alns_spl::MasterConfig;
using alns_spl::MasterSnapshot;
using alns_spl::MasterSolveResult;
using alns_spl::MasterBackendKind;
using alns_spl::RoutePool;
using alns_spl::RouteColumn;
using alns_spl::RoutePoolExtractStats;
using alns_spl::build_route_column;
using alns_spl::decodificar_seleccion_master;
using alns_spl::resolver_master_postproceso;

static void check(bool cond, const std::string &msg) {
  if (!cond) {
    std::cerr << "[FAIL] " << msg << "\n";
    std::exit(1);
  }
  std::cout << "[OK]   " << msg << "\n";
}

static std::vector<int> clientes_factibles(const InstanciaLRP &inst, int limite) {
  std::vector<int> ids;
  for (const auto &cliente : inst.clientes) {
    if (cliente.demanda <= inst.Q + 1e-9) {
      ids.push_back(cliente.id);
    }
    if (static_cast<int>(ids.size()) == limite) {
      break;
    }
  }
  return ids;
}

int main(int argc, char *argv[]) {
  if (argc < 2) {
    std::cerr << "Uso: ./test_alns_spl_master <instancia.dat>\n";
    return 1;
  }

  auto inst = leer_instancia(argv[1]);
  auto mat = construir_matriz_distancias(inst);
  auto sol_inicial = generar_solucion_inicial(inst, mat);

  RoutePool pool;
  RoutePoolExtractStats stats = pool.insertar_desde_estado(sol_inicial);
  check(stats.inserted > 0, "El pool base del master recibe rutas factibles");

  MasterSnapshot snapshot;
  snapshot.columnas = pool.columnas();
  snapshot.indices_originales.resize(snapshot.columnas.size());
  for (std::size_t i = 0; i < snapshot.indices_originales.size(); ++i) {
    snapshot.indices_originales[i] = i;
  }

  std::vector<int> clientes = clientes_factibles(inst, 3);
  check(clientes.size() == 3, "La instancia tiene al menos tres clientes unitariamente factibles");
  const int dep_id = inst.depositos.front().id;

  MasterConfig cfg;
  cfg.backend = MasterBackendKind::HighsCli;
  cfg.max_columnas_snapshot = snapshot.columnas.size();
  cfg.max_nodos_busqueda = 200000;

  MasterSolveResult master = resolver_master_postproceso(snapshot, mat, inst, cfg);
  check(master.solved, "El master resuelve el snapshot base del pool");
  check(master.decoded_valid, "La solucion base del master se decodifica valida");
  check(master.lp_duals_valid, "El master extrae duales LP sobre el mismo snapshot");
  check(master.customer_duals.size() == static_cast<std::size_t>(inst.num_clientes + 1),
        "El master devuelve un dual por cliente");
  check(master.depot_duals.size() == static_cast<std::size_t>(inst.num_clientes + inst.num_depositos + 1),
        "El master devuelve un dual por deposito indexado");
  check(master.backend_name == "highs-cli" || master.used_fallback,
        "El master intenta usar HiGHS y deja trazable el backend efectivo");
  check(master.estado_decodificado.objective() <= sol_inicial.objective() + 1e-9,
        "El master no empeora la solucion base protegida");

  MasterSolveResult master_repetido = resolver_master_postproceso(snapshot, mat, inst, cfg);
  check(master_repetido.used_incremental_snapshot,
        "El master reutiliza el orden incremental del snapshot en llamadas posteriores");
  check(master_repetido.used_warm_start,
        "El master reutiliza warm start en llamadas posteriores");
  check(master_repetido.reused_columns == snapshot.columnas.size(),
        "El snapshot repetido reaprovecha todas las columnas previas");
  check(master_repetido.lp_simplex_iterations >= 0,
        "La relajacion LP reporta iteraciones para medir costo posterior");
  check(master_repetido.mip_solve_time_sec >= 0.0,
        "El master reporta tiempo de CPU del MIP para comparaciones posteriores");
  check(master_repetido.lp_solve_time_sec <= master.lp_solve_time_sec + 0.02,
        "El warm start reduce o mantiene el costo LP en invocaciones posteriores");

  MasterSnapshot snapshot_extendido = snapshot;
  if (clientes.size() >= 2) {
    snapshot_extendido.columnas.push_back(
        build_route_column(Ruta(dep_id, {clientes[0], clientes[1]}), inst, mat));
    snapshot_extendido.indices_originales.push_back(snapshot.indices_originales.size());
    MasterSolveResult master_extendido = resolver_master_postproceso(snapshot_extendido, mat, inst, cfg);
    check(master_extendido.used_warm_start,
          "El master extiende la solucion previa como warm start al agregar columnas nuevas");
    check(master_extendido.reused_columns >= snapshot.columnas.size(),
          "El master reaprovecha columnas previas cuando el snapshot crece");
    check(master_extendido.added_columns > 0,
          "El master contabiliza columnas nuevas agregadas incrementalmente");
  }

  MasterConfig cfg_fallback = cfg;
  cfg_fallback.highs_executable_override = "/ruta/inexistente/highs";
  MasterSolveResult fallback = resolver_master_postproceso(snapshot, mat, inst, cfg_fallback);
  check(fallback.solved, "El master conserva un fallback interno si HiGHS falla");
  check(fallback.used_fallback, "El fallback interno queda marcado en el resultado");
  check(fallback.backend_name == "internal-exact",
        "El backend reportado cambia a interno cuando se activa el fallback");

  std::vector<RouteColumn> columnas_solapadas = pool.columnas();
  columnas_solapadas.push_back(
      build_route_column(Ruta(dep_id, {clientes[0], clientes[1]}), inst, mat));
  columnas_solapadas.push_back(
      build_route_column(Ruta(dep_id, {clientes[1], clientes[2]}), inst, mat));
  std::vector<std::size_t> seleccion_solapada;
  for (std::size_t i = 0; i < columnas_solapadas.size(); ++i) {
    seleccion_solapada.push_back(i);
  }
  MasterSolveResult limpio =
      decodificar_seleccion_master(columnas_solapadas, seleccion_solapada, mat, inst);
  auto validacion = validar_solucion(limpio.estado_decodificado, false);
  check(limpio.normalized, "La decodificacion del master ejecuta la normalizacion");
  check(validacion.factible, "La limpieza de sobrecobertura produce un EstadoLRP factible");

  int apariciones_cliente2 = 0;
  for (const auto &[dep, lista] : limpio.estado_decodificado.rutas) {
    (void)dep;
    for (const auto &ruta : lista) {
      apariciones_cliente2 +=
          static_cast<int>(std::count(ruta.clientes.begin(), ruta.clientes.end(), clientes[1]));
    }
  }
  check(apariciones_cliente2 == 1,
        "La limpieza elimina la sobrecobertura y deja una sola visita por cliente");

  std::cout << "\n[ALNS-SPL MASTER OK] Todos los checks pasaron.\n";
  return 0;
}
