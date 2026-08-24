#include "../src/brute_force/solver.h"
#include "../src/distancia.h"
#include "../src/experiments/shared.h"
#include "../src/parser.h"
#include "../src/solucion_inicial.h"

#include <chrono>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>

using experiments::ExperimentRecord;
using experiments::ExperimentRecipe;

struct MedicionBF {
  double costo = 0.0;
  double cpu_s = 0.0;
};

static MedicionBF run_bf(const EstadoLRP &sol_ini) {
  AlgoritmFuerzaBruta fb;
  auto t0 = std::chrono::steady_clock::now();
  auto res = fb.ejecutar(sol_ini);
  auto t1 = std::chrono::steady_clock::now();
  return {res.costo_final, std::chrono::duration<double>(t1 - t0).count()};
}

static double gap_pct(double referencia, double costo) {
  return (referencia > 1e-6) ? (costo - referencia) / referencia * 100.0 : 0.0;
}

int main(int argc, char *argv[]) {
  if (argc < 2) {
    std::cerr << "Uso: ./build/run_validation <inst1.dat> [inst2.dat ...]\n";
    return 1;
  }

  const auto all_recipes = experiments::recipes_benchmark();
  std::map<std::string, ExperimentRecipe> recipes_by_label;
  for (const auto &recipe : all_recipes) {
    recipes_by_label[recipe.etiqueta] = recipe;
  }
  const std::vector<ExperimentRecipe> selected = {
      recipes_by_label["A0"], recipes_by_label["A1"], recipes_by_label["A2"],
      recipes_by_label["A3CD"], recipes_by_label["MA|PM"]};

  std::vector<std::string> inputs;
  for (int i = 1; i < argc; ++i) {
    inputs.push_back(argv[i]);
  }

  const auto artifacts = experiments::crear_run_artifacts("validate", "ablation");
  std::vector<std::string> cli_args(argv, argv + argc);
  experiments::escribir_metadata_run(artifacts, cli_args, inputs, selected);
  std::ofstream csv(artifacts.root_dir / "validation_ablation.csv");
  std::ofstream log(artifacts.logs_dir / "validate.log");
  csv << "instancia,n,m,bf_costo,bf_cpu_seg,"
         "a0_costo,a0_cpu_seg,a0_gap_pct,a0_detail,"
         "a1_costo,a1_cpu_seg,a1_gap_pct,a1_origin,a1_detail,"
         "a2_costo,a2_cpu_seg,a2_gap_pct,a2_origin,a2_detail,"
         "a3_costo,a3_cpu_seg,a3_gap_pct,a3_origin,a3_detail,"
         "mapm_costo,mapm_cpu_seg,mapm_gap_pct,mapm_detail,"
         "delta_a1_vs_a0,delta_a2_vs_a1,delta_a3_vs_a2,delta_a3_vs_a0\n";

  const int wn = 18, wc = 10, wt = 8, wg = 8;
  auto line = [&]() { std::cout << std::string(115, '-') << "\n"; };
  line();
  std::cout << std::left << std::setw(wn) << "Instancia"
            << std::right << std::setw(wc) << "BF"
            << std::setw(wg) << "A0%"
            << std::setw(wg) << "A1%"
            << std::setw(wg) << "A2%"
            << std::setw(wg) << "A3%"
            << std::setw(wg) << "MAPM%"
            << std::setw(wt) << "A0s"
            << std::setw(wt) << "A1s"
            << std::setw(wt) << "A2s"
            << std::setw(wt) << "A3s"
            << "  Tendencia\n";
  line();

  double sum_a0 = 0.0, sum_a1 = 0.0, sum_a2 = 0.0, sum_a3 = 0.0;
  int cnt = 0;
  std::vector<ExperimentRecord> all_records;

  for (int i = 1; i < argc; ++i) {
    const std::string ruta = argv[i];
    try {
      auto inst = leer_instancia(ruta);
      auto mat = construir_matriz_distancias(inst);
      auto sol_ini = generar_solucion_inicial(inst, mat);

      MedicionBF bf = run_bf(sol_ini);
      ExperimentRecord m0 = experiments::ejecutar_receta_en_instancia(ruta, {}, recipes_by_label["A0"], artifacts);
      ExperimentRecord m1 = experiments::ejecutar_receta_en_instancia(ruta, {}, recipes_by_label["A1"], artifacts);
      ExperimentRecord m2 = experiments::ejecutar_receta_en_instancia(ruta, {}, recipes_by_label["A2"], artifacts);
      ExperimentRecord m3 = experiments::ejecutar_receta_en_instancia(ruta, {}, recipes_by_label["A3CD"], artifacts);
      ExperimentRecord mm = experiments::ejecutar_receta_en_instancia(ruta, {}, recipes_by_label["MA|PM"], artifacts);
      all_records.insert(all_records.end(), {m0, m1, m2, m3, mm});

      const double g0 = gap_pct(bf.costo, m0.costo_final);
      const double g1 = gap_pct(bf.costo, m1.costo_final);
      const double g2 = gap_pct(bf.costo, m2.costo_final);
      const double g3 = gap_pct(bf.costo, m3.costo_final);
      const double gm = gap_pct(bf.costo, mm.costo_final);

      std::string nombre = ruta;
      auto pos = ruta.find_last_of("/\\");
      if (pos != std::string::npos) nombre = ruta.substr(pos + 1);

      std::string tendencia;
      tendencia += (m1.costo_final <= m0.costo_final + 1e-9) ? "A1>=A0 " : "A1! ";
      tendencia += (m2.costo_final <= m1.costo_final + 1e-9) ? "A2>=A1 " : "A2! ";
      tendencia += (m3.costo_final <= m2.costo_final + 1e-9) ? "A3>=A2" : "A3!";

      std::cout << std::left << std::setw(wn) << nombre
                << std::right << std::fixed << std::setprecision(0) << std::setw(wc) << bf.costo
                << std::setprecision(2)
                << std::setw(wg) << g0
                << std::setw(wg) << g1
                << std::setw(wg) << g2
                << std::setw(wg) << g3
                << std::setw(wg) << gm
                << std::setw(wt) << m0.tiempo_seg
                << std::setw(wt) << m1.tiempo_seg
                << std::setw(wt) << m2.tiempo_seg
                << std::setw(wt) << m3.tiempo_seg
                << "  " << tendencia << "\n";

      csv << std::fixed << std::setprecision(6)
          << nombre << ',' << inst.num_clientes << ',' << inst.num_depositos << ','
          << bf.costo << ',' << bf.cpu_s << ','
          << m0.costo_final << ',' << m0.tiempo_seg << ',' << g0 << ',' << m0.detail_json_relpath << ','
          << m1.costo_final << ',' << m1.tiempo_seg << ',' << g1 << ','
          << experiments::label_or(m1, "best_solution_origin", "n/a") << ',' << m1.detail_json_relpath << ','
          << m2.costo_final << ',' << m2.tiempo_seg << ',' << g2 << ','
          << experiments::label_or(m2, "best_solution_origin", "n/a") << ',' << m2.detail_json_relpath << ','
          << m3.costo_final << ',' << m3.tiempo_seg << ',' << g3 << ','
          << experiments::label_or(m3, "best_solution_origin", "n/a") << ',' << m3.detail_json_relpath << ','
          << mm.costo_final << ',' << mm.tiempo_seg << ',' << gm << ',' << mm.detail_json_relpath << ','
          << (m0.costo_final - m1.costo_final) << ','
          << (m1.costo_final - m2.costo_final) << ','
          << (m2.costo_final - m3.costo_final) << ','
          << (m0.costo_final - m3.costo_final) << '\n';

      log << nombre << " bf=" << bf.costo
          << " a0=" << m0.costo_final << " a1=" << m1.costo_final
          << " a2=" << m2.costo_final << " a3=" << m3.costo_final
          << " mapm=" << mm.costo_final << "\n";

      sum_a0 += g0;
      sum_a1 += g1;
      sum_a2 += g2;
      sum_a3 += g3;
      ++cnt;
    } catch (const std::exception &e) {
      std::cerr << "ERROR en " << ruta << ": " << e.what() << "\n";
      log << "error=" << ruta << ' ' << e.what() << "\n";
    }
  }

  line();
  if (cnt > 0) {
    std::cout << "Gap promedio vs BF -> "
              << "A0=" << std::fixed << std::setprecision(2) << (sum_a0 / cnt) << "%  "
              << "A1=" << (sum_a1 / cnt) << "%  "
              << "A2=" << (sum_a2 / cnt) << "%  "
              << "A3=" << (sum_a3 / cnt) << "%\n";
  }
  experiments::exportar_registros_csv(all_records, artifacts.summary_csv_path.string());
  experiments::exportar_eventos_csv(all_records, artifacts.events_csv_path.string());
  std::cout << "CSV exportado -> " << (artifacts.root_dir / "validation_ablation.csv").string() << "\n";
  std::cout << "Resumen estructurado -> " << artifacts.summary_csv_path.string() << "\n";
  std::cout << "Eventos exportados -> " << artifacts.events_csv_path.string() << "\n";
  return 0;
}
