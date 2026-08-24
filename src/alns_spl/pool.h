#pragma once

#include "../estado.h"

#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

namespace alns_spl {

struct RouteColumn {
  int depot_id = 0;
  std::vector<int> clientes_ruta;
  std::vector<int> cobertura_clientes;
  double demanda_total = 0.0;
  double costo_ruta = 0.0;
  std::string clave_canonica;
  std::size_t hash_canonico = 0;
  int observaciones = 0;
  std::vector<int> parent_state_ids;
  int source_initial_count = 0;
  int source_alns_count = 0;
  int source_master_count = 0;

  Ruta a_ruta() const;
};

struct PoolStateMetadata {
  int state_id = 0;
  std::string source;
};

struct RoutePoolInsertResult {
  bool inserted = false;
  bool duplicate = false;
  bool replaced_existing = false;
  bool rejected = false;
  std::size_t index = 0;
};

struct RoutePoolExtractStats {
  int inserted = 0;
  int duplicates = 0;
  int rejected = 0;
};

struct RoutePoolPruneConfig {
  std::size_t max_columnas = 0;
  double fraccion_prune = 0.20;
  std::vector<double> customer_duals;
  std::vector<double> depot_duals;
  std::unordered_map<std::string, double> exact_route_reduced_costs;
  std::vector<std::string> protected_best_keys;
  std::vector<std::string> protected_master_keys;
};

struct RoutePoolSnapshotStats {
  int unique_routes = 0;
  int total_observations = 0;
  int distinct_parent_states = 0;
  double duplicate_rate = 0.0;
};

struct RoutePoolPruneStats {
  bool pruned = false;
  bool used_duals = false;
  int removed = 0;
  int protected_kept = 0;
};

std::string build_route_key(int depot_id, const std::vector<int> &clientes_ruta);
RouteColumn build_route_column(const Ruta &ruta, const InstanciaLRP &inst,
                               const Matriz &mat);
bool route_column_metadata_ok(const RouteColumn &columna, const InstanciaLRP &inst,
                              const Matriz &mat);

class RoutePool {
public:
  RoutePoolInsertResult insertar_ruta(const Ruta &ruta, const InstanciaLRP &inst,
                                      const Matriz &mat);
  RoutePoolInsertResult insertar_ruta(const Ruta &ruta, const InstanciaLRP &inst,
                                      const Matriz &mat, const PoolStateMetadata *meta);
  RoutePoolInsertResult insertar_ruta(const Ruta &ruta, const EstadoLRP &estado);
  RoutePoolInsertResult insertar_ruta(const Ruta &ruta, const EstadoLRP &estado,
                                      const PoolStateMetadata *meta);
  RoutePoolExtractStats insertar_desde_estado(const EstadoLRP &estado,
                                              const PoolStateMetadata *meta = nullptr);
  RoutePoolPruneStats podar(const RoutePoolPruneConfig &cfg);
  RoutePoolSnapshotStats snapshot_stats() const;

  bool contiene_clave(const std::string &clave) const;
  std::size_t size() const { return columnas_.size(); }
  bool empty() const { return columnas_.empty(); }

  const std::vector<RouteColumn> &columnas() const { return columnas_; }

private:
  std::vector<RouteColumn> columnas_;
  std::unordered_map<std::string, std::size_t> indice_por_clave_;
};

} // namespace alns_spl
