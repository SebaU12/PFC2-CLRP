#include "../src/experiments/shared.h"

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>

namespace fs = std::filesystem;

int main(int argc, char *argv[]) {
  if (argc < 2) {
    std::cerr << "Uso: ./build/export_plot_data <instancia1.dat> [instancia2.dat] ...\n";
    return 1;
  }

  std::vector<std::string> archivos;
  for (int i = 1; i < argc; ++i) {
    archivos.push_back(argv[i]);
  }

  auto recipes = experiments::seleccionar_recipes("graficos");
  const auto artifacts = experiments::crear_run_artifacts("plot-data", "plot-data");
  std::vector<std::string> cli_args(argv, argv + argc);
  experiments::escribir_metadata_run(artifacts, cli_args, archivos, recipes);
  std::ofstream log(artifacts.logs_dir / "graficos.log");

  std::cout << "Generando datos de graficos para " << archivos.size() << " instancia(s)...\n";
  std::cout << "Run dir: " << artifacts.root_dir.string() << "\n\n";

  std::vector<experiments::ExperimentRecord> registros;
  for (const auto &ruta : archivos) {
    if (!fs::exists(ruta)) {
      std::cerr << "[ERROR] No existe: " << ruta << "\n";
      continue;
    }
    for (const auto &recipe : recipes) {
      auto rec = experiments::ejecutar_receta_en_instancia(ruta, {}, recipe, artifacts);
      registros.push_back(rec);
      std::cout << "  - " << rec.nombre << " / " << recipe.etiqueta
                << " costo=" << static_cast<long long>(rec.costo_final)
                << " cpu=" << std::fixed << std::setprecision(1) << rec.tiempo_seg << "s\n";
      log << rec.nombre << ',' << recipe.etiqueta << ',' << rec.detail_json_relpath << "\n";
    }
  }

  experiments::exportar_registros_csv(registros, artifacts.summary_csv_path.string());
  experiments::exportar_eventos_csv(registros, artifacts.events_csv_path.string());
  std::cout << "Resumen exportado -> " << artifacts.summary_csv_path.string() << "\n";
  std::cout << "Eventos exportados -> " << artifacts.events_csv_path.string() << "\n";
  std::cout << "Para generar figuras ejecuta:\n";
  std::cout << "  python3 scripts/plot_results.py --dir " << artifacts.root_dir.string() << "\n";
  return 0;
}
