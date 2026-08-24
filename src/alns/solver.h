// =============================================================================
// solver.h — AlgoritmALNS: el ALNS envuelto en la interfaz IAlgoritmo
// =============================================================================
//
// Este archivo es el "pegamento" entre el motor genérico del ALNS (alns.cpp)
// y la interfaz común IAlgoritmo que todos los algoritmos deben implementar.
//
// ¿Para qué existe esta capa intermedia?
//   - El código de benchmark y comparación (benchmark.cpp, validate.cpp) solo
//     conoce la interfaz IAlgoritmo. Puede recibir un AlgoritmALNS o un
//     AlgoritmMAPM sin saber cuál es cuál.
//   - Esto permite intercambiarlos fácilmente para comparar resultados.
//
// Para usar el ALNS desde fuera, basta con:
//   AlgoritmALNS alns(config, destroyers, repairers);
//   auto resultado = alns.ejecutar(sol_inicial);
//
// =============================================================================
#pragma once
#include "../algoritmo.h"
#include "alns.h"
#include "operadores.h"

struct ALNSRunStats {
  double time_destroy = 0.0;
  double time_repair = 0.0;
  double time_local_search = 0.0;
  double time_acceptance = 0.0;
  double time_pool_insert = 0.0;
  double time_pool_prune = 0.0;
  double time_dual_scoring = 0.0;
  double time_master_build = 0.0;
  double time_master_lp = 0.0;
  double time_master_mip = 0.0;
  double time_master_decode = 0.0;
  double time_validation = 0.0;
};

class AlgoritmALNS : public IAlgoritmo {
public:
  // Constructor: recibe la configuración y los catálogos de operadores.
  // Se guardan por movimiento (no copia) para evitar duplicar los vectores.
  AlgoritmALNS(ConfigALNS cfg, std::vector<OperadorFn> destroyers,
               std::vector<OperadorFn> repairers);

  // Ejecuta el ALNS completo y devuelve la mejor solución encontrada.
  ResultadoAlgoritmo ejecutar(const EstadoLRP &sol_inicial) override;
  EstadisticasAlgoritmo estadisticas() const override;

  // Nombre para reportes y logs
  std::string nombre() const override { return "ALNS"; }

private:
  ConfigALNS cfg_;
  std::vector<OperadorFn> destroyers_;
  std::vector<OperadorFn> repairers_;
  ALNSRunStats last_run_stats_;
};
