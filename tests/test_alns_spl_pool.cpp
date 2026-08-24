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

using alns_spl::RoutePool;
using alns_spl::RoutePoolExtractStats;
using alns_spl::RoutePoolInsertResult;
using alns_spl::build_route_key;
using alns_spl::route_column_metadata_ok;

static void check(bool cond, const std::string &msg) {
  if (!cond) {
    std::cerr << "[FAIL] " << msg << "\n";
    std::exit(1);
  }
  std::cout << "[OK]   " << msg << "\n";
}

static int contar_rutas_activas(const EstadoLRP &estado) {
  int total = 0;
  for (const auto &[dep_id, lista] : estado.rutas) {
    for (const auto &ruta : lista) {
      if (!ruta.clientes.empty()) {
        ++total;
      }
    }
  }
  return total;
}

static const Ruta *primera_ruta_no_vacia(const EstadoLRP &estado) {
  for (const auto &[dep_id, lista] : estado.rutas) {
    for (const auto &ruta : lista) {
      if (!ruta.clientes.empty()) {
        return &ruta;
      }
    }
  }
  return nullptr;
}

static Ruta construir_ruta_de_dos_clientes(const InstanciaLRP &inst) {
  for (int i = 0; i < inst.num_clientes; ++i) {
    for (int j = i + 1; j < inst.num_clientes; ++j) {
      double demanda = inst.clientes[i].demanda + inst.clientes[j].demanda;
      if (demanda <= inst.Q + 1e-9) {
        return Ruta(inst.depositos.front().id,
                    {inst.clientes[i].id, inst.clientes[j].id});
      }
    }
  }

  std::cerr << "No se encontro una ruta valida de dos clientes para el test\n";
  std::exit(1);
}

int main(int argc, char *argv[]) {
  if (argc < 2) {
    std::cerr << "Uso: ./test_alns_spl_pool <instancia.dat>\n";
    return 1;
  }

  auto inst = leer_instancia(argv[1]);
  auto mat = construir_matriz_distancias(inst);
  auto sol_inicial = generar_solucion_inicial(inst, mat);

  auto val_inicial = validar_solucion(sol_inicial, false);
  check(val_inicial.factible, "La solucion inicial usada para extraer columnas es factible");

  RoutePool pool;
  RoutePoolExtractStats stats = pool.insertar_desde_estado(sol_inicial);
  const int rutas_activas = contar_rutas_activas(sol_inicial);

  check(stats.inserted == rutas_activas,
        "El pool inserta una columna por cada ruta activa de la solucion inicial");
  check(stats.duplicates == 0, "La primera extraccion no genera duplicados");
  check(stats.rejected == 0, "La primera extraccion no rechaza rutas validas");
  check(static_cast<int>(pool.size()) == rutas_activas,
        "El tamano del pool coincide con las rutas activas extraidas");

  for (const auto &columna : pool.columnas()) {
    check(route_column_metadata_ok(columna, inst, mat),
          "Cada columna conserva metadata consistente y reutilizable");
  }

  Rutas reconstruidas;
  for (const auto &columna : pool.columnas()) {
    reconstruidas[columna.depot_id].push_back(columna.a_ruta());
  }
  EstadoLRP reconstruido(reconstruidas, sol_inicial.depositos_abiertos, {}, mat, inst);
  auto val_reconstruido = validar_solucion(reconstruido, false);
  check(val_reconstruido.factible,
        "Reconstruir el estado desde las columnas mantiene semantica VAL:OK");
  check(std::abs(reconstruido.objective() - sol_inicial.objective()) < 1e-9,
        "Reconstruir desde el pool preserva el costo de la solucion base");

  const Ruta *ruta_existente = primera_ruta_no_vacia(sol_inicial);
  check(ruta_existente != nullptr, "Existe al menos una ruta activa para probar duplicados");
  const std::size_t tam_antes_duplicado = pool.size();
  RoutePoolInsertResult dup = pool.insertar_ruta(*ruta_existente, sol_inicial);
  check(dup.duplicate, "Insertar la misma ruta exacta se detecta como duplicado");
  check(pool.size() == tam_antes_duplicado,
        "Un duplicado exacto no aumenta el tamano del pool");

  RoutePool pool_por_conjunto;
  Ruta ruta_manual = construir_ruta_de_dos_clientes(inst);
  RoutePoolInsertResult primera = pool_por_conjunto.insertar_ruta(ruta_manual, inst, mat);
  check(primera.inserted, "Una ruta manual valida puede insertarse en el pool");
  Ruta ruta_reordenada = ruta_manual;
  std::reverse(ruta_reordenada.clientes.begin(), ruta_reordenada.clientes.end());
  RoutePoolInsertResult misma_cobertura =
      pool_por_conjunto.insertar_ruta(ruta_reordenada, inst, mat);
  check(misma_cobertura.duplicate,
        "El hashing canonico deduplica rutas con el mismo conjunto de clientes");
  check(pool_por_conjunto.size() == 1,
        "El pool conserva una sola columna por deposito y conjunto de clientes");
  check(pool_por_conjunto.contiene_clave(
            build_route_key(ruta_manual.id_deposito, ruta_manual.clientes)),
        "La clave canonica del pool queda registrada");

  Ruta ruta_invalida = ruta_manual;
  ruta_invalida.clientes.push_back(ruta_manual.clientes.front());
  RoutePoolInsertResult invalida = pool.insertar_ruta(ruta_invalida, inst, mat);
  check(invalida.rejected, "El pool rechaza rutas con metadata invalida");

  std::cout << "\n[ALNS-SPL POOL OK] Todos los checks pasaron.\n";
  return 0;
}
