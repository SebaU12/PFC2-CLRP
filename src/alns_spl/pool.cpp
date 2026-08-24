#include "pool.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <sstream>
#include <unordered_set>

namespace alns_spl {

namespace {

std::vector<int> sorted_unique(std::vector<int> clientes) {
  std::sort(clientes.begin(), clientes.end());
  clientes.erase(std::unique(clientes.begin(), clientes.end()), clientes.end());
  return clientes;
}

double compute_route_cost(const Ruta &ruta, const InstanciaLRP &inst,
                          const Matriz &mat) {
  if (ruta.clientes.empty()) {
    return 0.0;
  }

  const int idx_dep = ruta.id_deposito - 1;
  double costo = inst.F;
  costo += mat[idx_dep][ruta.clientes.front() - 1];
  for (int i = 0; i + 1 < static_cast<int>(ruta.clientes.size()); ++i) {
    costo += mat[ruta.clientes[i] - 1][ruta.clientes[i + 1] - 1];
  }
  costo += mat[ruta.clientes.back() - 1][idx_dep];
  return costo;
}

double compute_route_load(const Ruta &ruta, const InstanciaLRP &inst) {
  double demanda = 0.0;
  for (int cliente_id : ruta.clientes) {
    demanda += inst.clientes[cliente_id - 1].demanda;
  }
  return demanda;
}

bool client_ids_in_range(const std::vector<int> &clientes, const InstanciaLRP &inst) {
  return std::all_of(clientes.begin(), clientes.end(), [&](int cliente_id) {
    return 1 <= cliente_id && cliente_id <= inst.num_clientes;
  });
}

} // namespace

void apply_pool_metadata(RouteColumn &columna, const PoolStateMetadata *meta) {
  if (meta == nullptr) {
    return;
  }
  if (meta->state_id > 0 &&
      std::find(columna.parent_state_ids.begin(), columna.parent_state_ids.end(), meta->state_id) ==
          columna.parent_state_ids.end()) {
    columna.parent_state_ids.push_back(meta->state_id);
  }
  if (meta->source == "initial") {
    columna.source_initial_count += 1;
  } else if (meta->source.rfind("master", 0) == 0) {
    columna.source_master_count += 1;
  } else {
    columna.source_alns_count += 1;
  }
}

Ruta RouteColumn::a_ruta() const {
  Ruta ruta(depot_id, clientes_ruta);
  ruta.costo = costo_ruta;
  ruta.demanda_acumulada = demanda_total;
  return ruta;
}

std::string build_route_key(int depot_id, const std::vector<int> &clientes_ruta) {
  std::vector<int> cobertura = sorted_unique(clientes_ruta);
  std::ostringstream out;
  out << depot_id << ':';
  for (std::size_t i = 0; i < cobertura.size(); ++i) {
    if (i > 0) {
      out << ',';
    }
    out << cobertura[i];
  }
  return out.str();
}

RouteColumn build_route_column(const Ruta &ruta, const InstanciaLRP &inst,
                               const Matriz &mat) {
  RouteColumn columna;
  columna.depot_id = ruta.id_deposito;
  columna.clientes_ruta = ruta.clientes;
  columna.cobertura_clientes = sorted_unique(ruta.clientes);
  columna.demanda_total = client_ids_in_range(ruta.clientes, inst)
                              ? compute_route_load(ruta, inst)
                              : std::numeric_limits<double>::quiet_NaN();
  columna.costo_ruta = client_ids_in_range(ruta.clientes, inst) &&
                               ruta.id_deposito >= inst.num_clientes + 1 &&
                               ruta.id_deposito <= inst.num_clientes + inst.num_depositos
                           ? compute_route_cost(ruta, inst, mat)
                           : std::numeric_limits<double>::quiet_NaN();
  columna.clave_canonica = build_route_key(ruta.id_deposito, ruta.clientes);
  columna.hash_canonico = std::hash<std::string>{}(columna.clave_canonica);
  columna.observaciones = 1;
  return columna;
}

bool route_column_metadata_ok(const RouteColumn &columna, const InstanciaLRP &inst,
                              const Matriz &mat) {
  const bool depot_ok = columna.depot_id >= inst.num_clientes + 1 &&
                        columna.depot_id <= inst.num_clientes + inst.num_depositos;
  if (!depot_ok) {
    return false;
  }

  if (columna.clientes_ruta.empty()) {
    return false;
  }

  if (!client_ids_in_range(columna.clientes_ruta, inst)) {
    return false;
  }

  std::set<int> unicos(columna.clientes_ruta.begin(), columna.clientes_ruta.end());
  if (unicos.size() != columna.clientes_ruta.size()) {
    return false;
  }

  std::vector<int> cobertura_esperada = sorted_unique(columna.clientes_ruta);
  if (columna.cobertura_clientes != cobertura_esperada) {
    return false;
  }

  if (columna.clave_canonica != build_route_key(columna.depot_id, columna.clientes_ruta)) {
    return false;
  }

  if (columna.hash_canonico != std::hash<std::string>{}(columna.clave_canonica)) {
    return false;
  }

  const Ruta ruta = columna.a_ruta();
  const double demanda_esperada = compute_route_load(ruta, inst);
  const double costo_esperado = compute_route_cost(ruta, inst, mat);

  if (std::abs(columna.demanda_total - demanda_esperada) > 1e-9) {
    return false;
  }

  if (std::abs(columna.costo_ruta - costo_esperado) > 1e-9) {
    return false;
  }

  return columna.demanda_total <= inst.Q + 1e-9;
}

RoutePoolInsertResult RoutePool::insertar_ruta(const Ruta &ruta, const InstanciaLRP &inst,
                                               const Matriz &mat) {
  return insertar_ruta(ruta, inst, mat, nullptr);
}

RoutePoolInsertResult RoutePool::insertar_ruta(const Ruta &ruta, const InstanciaLRP &inst,
                                               const Matriz &mat,
                                               const PoolStateMetadata *meta) {
  RoutePoolInsertResult resultado;
  RouteColumn columna = build_route_column(ruta, inst, mat);
  if (!route_column_metadata_ok(columna, inst, mat)) {
    resultado.rejected = true;
    return resultado;
  }
  apply_pool_metadata(columna, meta);

  auto it = indice_por_clave_.find(columna.clave_canonica);
  if (it == indice_por_clave_.end()) {
    const std::size_t index = columnas_.size();
    columnas_.push_back(std::move(columna));
    indice_por_clave_[columnas_.back().clave_canonica] = index;
    resultado.inserted = true;
    resultado.index = index;
    return resultado;
  }

  resultado.duplicate = true;
  resultado.index = it->second;

  RouteColumn &existente = columnas_[it->second];
  const int observaciones_previas = existente.observaciones;
  if (columna.costo_ruta + 1e-9 < existente.costo_ruta) {
    columna.observaciones = observaciones_previas + 1;
    for (int parent_id : existente.parent_state_ids) {
      if (std::find(columna.parent_state_ids.begin(), columna.parent_state_ids.end(), parent_id) ==
          columna.parent_state_ids.end()) {
        columna.parent_state_ids.push_back(parent_id);
      }
    }
    columna.source_initial_count += existente.source_initial_count;
    columna.source_alns_count += existente.source_alns_count;
    columna.source_master_count += existente.source_master_count;
    existente = std::move(columna);
    resultado.replaced_existing = true;
  } else {
    existente.observaciones = observaciones_previas + 1;
    apply_pool_metadata(existente, meta);
  }

  return resultado;
}

RoutePoolInsertResult RoutePool::insertar_ruta(const Ruta &ruta, const EstadoLRP &estado) {
  return insertar_ruta(ruta, estado, nullptr);
}

RoutePoolInsertResult RoutePool::insertar_ruta(const Ruta &ruta, const EstadoLRP &estado,
                                               const PoolStateMetadata *meta) {
  return insertar_ruta(ruta, *estado.datos, *estado.matriz, meta);
}

RoutePoolExtractStats RoutePool::insertar_desde_estado(const EstadoLRP &estado,
                                                       const PoolStateMetadata *meta) {
  RoutePoolExtractStats stats;

  for (const auto &[dep_id, lista_rutas] : estado.rutas) {
    for (const Ruta &ruta : lista_rutas) {
      if (ruta.clientes.empty() || ruta.id_deposito != dep_id) {
        ++stats.rejected;
        continue;
      }

      RoutePoolInsertResult res = insertar_ruta(ruta, estado, meta);
      if (res.inserted) {
        ++stats.inserted;
      } else if (res.duplicate) {
        ++stats.duplicates;
      } else if (res.rejected) {
        ++stats.rejected;
      }
    }
  }

  return stats;
}

RoutePoolSnapshotStats RoutePool::snapshot_stats() const {
  RoutePoolSnapshotStats stats;
  stats.unique_routes = static_cast<int>(columnas_.size());
  std::set<int> parent_states;
  for (const auto &col : columnas_) {
    stats.total_observations += col.observaciones;
    for (int parent_id : col.parent_state_ids) {
      if (parent_id > 0) {
        parent_states.insert(parent_id);
      }
    }
  }
  stats.distinct_parent_states = static_cast<int>(parent_states.size());
  if (stats.total_observations > 0) {
    stats.duplicate_rate = 1.0 - static_cast<double>(stats.unique_routes) /
                                     static_cast<double>(stats.total_observations);
  }
  return stats;
}

bool RoutePool::contiene_clave(const std::string &clave) const {
  return indice_por_clave_.find(clave) != indice_por_clave_.end();
}

RoutePoolPruneStats RoutePool::podar(const RoutePoolPruneConfig &cfg) {
  RoutePoolPruneStats stats;
  if (cfg.max_columnas == 0 || columnas_.size() <= cfg.max_columnas) {
    return stats;
  }

  const bool duals_valid = !cfg.customer_duals.empty() && !cfg.depot_duals.empty();
  stats.used_duals = duals_valid;

  std::unordered_set<std::string> protegidas;
  for (const auto &key : cfg.protected_best_keys) {
    protegidas.insert(key);
  }
  for (const auto &key : cfg.protected_master_keys) {
    protegidas.insert(key);
  }

  struct RankedColumn {
    std::size_t idx = 0;
    double score = 0.0;
    bool protegida = false;
  };

  std::vector<RankedColumn> ranking;
  ranking.reserve(columnas_.size());
  for (std::size_t i = 0; i < columnas_.size(); ++i) {
    const auto &col = columnas_[i];
    const bool protegida = protegidas.count(col.clave_canonica) > 0;
    double score = 0.0;
    if (duals_valid) {
      auto exact_it = cfg.exact_route_reduced_costs.find(col.clave_canonica);
      if (exact_it != cfg.exact_route_reduced_costs.end()) {
        score = exact_it->second;
        ranking.push_back({i, score, protegida});
        continue;
      }
      double suma_pi = 0.0;
      for (int cliente : col.cobertura_clientes) {
        if (cliente >= 0 && cliente < static_cast<int>(cfg.customer_duals.size())) {
          suma_pi += cfg.customer_duals[cliente];
        }
      }
      double mu = 0.0;
      if (col.depot_id >= 0 && col.depot_id < static_cast<int>(cfg.depot_duals.size())) {
        mu = cfg.depot_duals[col.depot_id];
      }
      score = col.costo_ruta - suma_pi - col.demanda_total * mu;
    } else {
      score = col.costo_ruta / static_cast<double>(std::max<std::size_t>(1, col.cobertura_clientes.size()));
    }
    ranking.push_back({i, score, protegida});
  }

  std::size_t target_remove = std::max<std::size_t>(1, static_cast<std::size_t>(
      std::ceil(static_cast<double>(columnas_.size()) * cfg.fraccion_prune)));
  target_remove = std::min(target_remove, columnas_.size() - cfg.max_columnas);

  std::unordered_set<std::size_t> remove_indices;
  std::vector<RankedColumn> candidatas;
  candidatas.reserve(ranking.size());
  for (const auto &rc : ranking) {
    if (rc.protegida) {
      ++stats.protected_kept;
    } else {
      candidatas.push_back(rc);
    }
  }

  if (candidatas.size() <= target_remove) {
    for (const auto &rc : candidatas) {
      remove_indices.insert(rc.idx);
    }
  } else {
    auto worse_first = [](const RankedColumn &a, const RankedColumn &b) {
      if (std::abs(a.score - b.score) > 1e-9) {
        return a.score > b.score; // higher reduced-cost score = worse column
      }
      return a.idx > b.idx;
    };
    std::nth_element(candidatas.begin(), candidatas.begin() + target_remove, candidatas.end(), worse_first);
    for (std::size_t i = 0; i < target_remove; ++i) {
      remove_indices.insert(candidatas[i].idx);
    }
  }

  if (remove_indices.empty()) {
    return stats;
  }

  std::vector<RouteColumn> nuevas_columnas;
  nuevas_columnas.reserve(columnas_.size() - remove_indices.size());
  indice_por_clave_.clear();
  for (std::size_t i = 0; i < columnas_.size(); ++i) {
    if (remove_indices.count(i) > 0) {
      continue;
    }
    indice_por_clave_[columnas_[i].clave_canonica] = nuevas_columnas.size();
    nuevas_columnas.push_back(std::move(columnas_[i]));
  }
  stats.removed = static_cast<int>(columnas_.size() - nuevas_columnas.size());
  columnas_ = std::move(nuevas_columnas);
  stats.pruned = stats.removed > 0;
  return stats;
}

} // namespace alns_spl
