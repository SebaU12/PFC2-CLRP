#include "../src/alns/solver.h"
#include "../src/estado.h"
#include "../src/experiments/shared.h"
#include "../src/export_json.h"
#include "../src/parser.h"
#include "../src/solucion_inicial.h"

#include <fstream>
#include <iostream>

int main(int argc, char *argv[]) {
  if (argc < 2) {
    std::cerr << "Uso: ./build/lrp_solve <instancia.dat>\n";
    return 1;
  }

  auto inst = leer_instancia(argv[1]);
  mostrar_resumen(inst);
  auto mat = construir_matriz_distancias(inst);
  auto sol_inicial = generar_solucion_inicial(inst, mat);

  std::cout << "Costo solucion inicial: " << sol_inicial.objective() << "\n";

  AlgoritmALNS algo(experiments::config_alns_base(), experiments::destroyers_base(),
                    experiments::repairers_base());

  const auto artifacts = experiments::crear_run_artifacts("single-run", "alns");
  std::vector<std::string> cli_args(argv, argv + argc);
  experiments::escribir_metadata_run(artifacts, cli_args, {argv[1]}, {});
  std::ofstream log(artifacts.logs_dir / "single-run.log");

  std::cout << "Ejecutando " << algo.nombre() << " ("
            << experiments::config_alns_base().max_iteraciones << " iteraciones)...\n";
  auto resultado = algo.ejecutar(sol_inicial);
  resultado.mejor_estado.imprimir_solucion();

  int n_rutas = 0;
  for (const auto &[d, l] : resultado.mejor_estado.rutas) {
    (void)d;
    n_rutas += static_cast<int>(l.size());
  }

  std::cout << "\n-- Resultado --\n";
  std::cout << "Costo inicial: " << resultado.costo_inicial << "\n";
  std::cout << "Costo final:   " << resultado.costo_final << "\n";
  std::cout << "Mejora:        " << resultado.costo_inicial - resultado.costo_final << "\n";
  std::cout << "Vehiculos:     " << n_rutas << "\n";

  const std::string stem = experiments::sanitize_token(inst.nombre.empty() ? std::string("instancia") : inst.nombre);
  const auto run_solution = artifacts.runs_dir / (stem + "__ALNS__solution.json");
  exportar_solucion_json(resultado.mejor_estado, run_solution.string());
  log << "solution_json=" << run_solution.string() << "\n";

  std::cout << "Run dir:       " << artifacts.root_dir.string() << "\n";
  std::cout << "JSON exportado -> " << run_solution.string() << "\n";
  return 0;
}
