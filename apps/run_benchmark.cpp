#include "../src/experiments/shared.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <numeric>
#include <optional>
#include <set>
#include <stdexcept>
#include <string_view>
#include <tuple>

namespace fs = std::filesystem;
using experiments::ExperimentRecord;
using experiments::ExperimentRecipe;

namespace {

constexpr double kEpsRel = 1e-6;

struct AggregateStats {
  int observations = 0;
  double mean = 0.0;
  double median = 0.0;
  double stddev = 0.0;
  double iqr = 0.0;
  double p10 = 0.0;
  double p90 = 0.0;
  int wins = 0;
  int ties = 0;
  int losses = 0;
};

struct InstanceAlgorithmSummary {
  std::string instancia;
  std::string algoritmo;
  int n = 0;
  int m = 0;
  int observations = 0;
  double best_cost = 0.0;
  double mean_cost = 0.0;
  double median_cost = 0.0;
  double std_cost = 0.0;
  double worst_cost = 0.0;
  double mean_gap = 0.0;
  double median_gap = 0.0;
};

struct TargetSummary {
  std::string instancia;
  std::string algoritmo;
  int n = 0;
  int m = 0;
  double delta = 0.0;
  double best_experimental_cost = 0.0;
  double target_cost = 0.0;
  int observations = 0;
  double success_rate_to_target = 0.0;
  double time_to_target = -1.0;
  double median_time_to_target = -1.0;
  double best_time_to_target = -1.0;
};

struct BenchmarkCliOptions {
  std::string mode = "suite";
  std::optional<int> exact_n;
  std::optional<double> time_limit_sec;
  std::string profile_name;
};

int instance_n_from_name(const std::string &name) {
  constexpr std::string_view prefix = "coord";
  if (name.compare(0, prefix.size(), prefix) != 0) {
    return 0;
  }
  std::size_t pos = prefix.size();
  int value = 0;
  while (pos < name.size() && std::isdigit(static_cast<unsigned char>(name[pos]))) {
    value = value * 10 + (name[pos] - '0');
    ++pos;
  }
  return value;
}

std::optional<int> parse_size_filter(const std::string &value) {
  if (value.empty() || value == "all") {
    return std::nullopt;
  }
  std::string digits = value;
  if ((value[0] == 'n' || value[0] == 'N') && value.size() > 1) {
    digits = value.substr(1);
  }
  for (char ch : digits) {
    if (!std::isdigit(static_cast<unsigned char>(ch))) {
      throw std::invalid_argument("Filtro de tamano invalido: '" + value + "'");
    }
  }
  return std::stoi(digits);
}

BenchmarkCliOptions parse_cli_options(int argc, char *argv[]) {
  BenchmarkCliOptions opts;
  int argi = 3;
  if (argc >= 4 && std::string_view(argv[3]).rfind("--", 0) != 0) {
    opts.mode = argv[3];
    argi = 4;
  }
  while (argi < argc) {
    const std::string arg = argv[argi];
    if ((arg == "--size" || arg == "--instances") && argi + 1 < argc) {
      opts.exact_n = parse_size_filter(argv[++argi]);
    } else if ((arg == "--time-limit" || arg == "--time-limit-sec") && argi + 1 < argc) {
      opts.time_limit_sec = std::stod(argv[++argi]);
      if (*opts.time_limit_sec <= 0.0) {
        throw std::invalid_argument("El time-limit debe ser > 0");
      }
    } else if (arg == "--profile" && argi + 1 < argc) {
      opts.profile_name = argv[++argi];
    } else {
      throw std::invalid_argument("Argumento no reconocido: '" + arg + "'");
    }
    ++argi;
  }
  return opts;
}

bool matches_instance_filter(const std::string &instance_name, const BenchmarkCliOptions &opts) {
  if (!opts.exact_n.has_value()) {
    return true;
  }
  return instance_n_from_name(instance_name) == *opts.exact_n;
}

double percentile_sorted(const std::vector<double> &sorted, double p) {
  if (sorted.empty()) {
    return 0.0;
  }
  const double clamped = std::clamp(p, 0.0, 1.0);
  const double pos = clamped * static_cast<double>(sorted.size() - 1);
  const std::size_t lo = static_cast<std::size_t>(std::floor(pos));
  const std::size_t hi = static_cast<std::size_t>(std::ceil(pos));
  if (lo == hi) {
    return sorted[lo];
  }
  const double frac = pos - static_cast<double>(lo);
  return sorted[lo] + (sorted[hi] - sorted[lo]) * frac;
}

double stddev_from_sorted(const std::vector<double> &sorted, double mean) {
  if (sorted.empty()) {
    return 0.0;
  }
  double sq_sum = 0.0;
  for (double v : sorted) {
    const double d = v - mean;
    sq_sum += d * d;
  }
  return std::sqrt(sq_sum / static_cast<double>(sorted.size()));
}

std::optional<double> first_time_to_target(const ExperimentRecord &r, double target_cost) {
  if (r.costo_inicial <= target_cost + 1e-9) {
    return 0.0;
  }
  // trace_anytime contiene solo mejoras, ya ordenadas por tiempo
  for (const auto &[elapsed, best] : r.trace_anytime) {
    if (best <= target_cost + 1e-9) {
      return elapsed;
    }
  }
  if (r.costo_final <= target_cost + 1e-9) {
    return r.tiempo_seg;
  }
  return std::nullopt;
}

std::map<std::string, AggregateStats>
calcular_agregados(const std::vector<ExperimentRecord> &resultados,
                   const std::vector<ExperimentRecipe> &recipes) {
  std::map<std::string, std::vector<double>> rpds_by_algorithm;
  std::map<std::string, AggregateStats> stats_by_algorithm;

  for (const auto &recipe : recipes) {
    stats_by_algorithm.try_emplace(recipe.etiqueta);
  }

  for (const auto &r : resultados) {
    if (r.bks <= 0.0) {
      continue;
    }
    const double rpd = 100.0 * (r.costo_final - r.bks) / r.bks;
    rpds_by_algorithm[r.algoritmo].push_back(rpd);
  }

  using Key = std::tuple<std::string, int>;
  std::map<Key, std::vector<const ExperimentRecord *>> by_instance_seed;
  for (const auto &r : resultados) {
    by_instance_seed[{r.nombre, r.seed}].push_back(&r);
  }

  for (const auto &[key, rows] : by_instance_seed) {
    (void)key;
    if (rows.empty()) {
      continue;
    }
    double best = rows.front()->costo_final;
    for (const auto *row : rows) {
      best = std::min(best, row->costo_final);
    }
    std::vector<const ExperimentRecord *> tied_rows;
    for (const auto *row : rows) {
      const double tol = kEpsRel * std::max(1.0, std::abs(best));
      if (std::abs(row->costo_final - best) <= tol) {
        tied_rows.push_back(row);
      }
    }
    const bool unique_win = tied_rows.size() == 1;
    for (const auto *row : rows) {
      AggregateStats &stats = stats_by_algorithm[row->algoritmo];
      bool is_tied_best = false;
      for (const auto *best_row : tied_rows) {
        if (best_row->algoritmo == row->algoritmo) {
          is_tied_best = true;
          break;
        }
      }
      if (!is_tied_best) {
        stats.losses += 1;
      } else if (unique_win) {
        stats.wins += 1;
      } else {
        stats.ties += 1;
      }
    }
  }

  for (auto &[algoritmo, values] : rpds_by_algorithm) {
    if (values.empty()) {
      continue;
    }
    std::sort(values.begin(), values.end());
    AggregateStats &stats = stats_by_algorithm[algoritmo];
    stats.observations = static_cast<int>(values.size());
    const double sum = std::accumulate(values.begin(), values.end(), 0.0);
    stats.mean = sum / static_cast<double>(values.size());
    stats.median = percentile_sorted(values, 0.5);
    stats.p10 = percentile_sorted(values, 0.10);
    stats.p90 = percentile_sorted(values, 0.90);
    const double q1 = percentile_sorted(values, 0.25);
    const double q3 = percentile_sorted(values, 0.75);
    stats.iqr = q3 - q1;
    double sq_sum = 0.0;
    for (double v : values) {
      const double d = v - stats.mean;
      sq_sum += d * d;
    }
    stats.stddev = std::sqrt(sq_sum / static_cast<double>(values.size()));
  }

  return stats_by_algorithm;
}

void exportar_agregados_csv(const std::map<std::string, AggregateStats> &stats_by_algorithm,
                            const fs::path &ruta) {
  std::ofstream f(ruta);
  f << "algoritmo,observaciones,rpd_mean,rpd_median,rpd_stddev,rpd_iqr,rpd_p10,rpd_p90,wins,ties,losses\n";
  for (const auto &[algoritmo, s] : stats_by_algorithm) {
    f << algoritmo << ',' << s.observations << ','
      << std::fixed << std::setprecision(6)
      << s.mean << ',' << s.median << ',' << s.stddev << ',' << s.iqr << ','
      << s.p10 << ',' << s.p90 << ',' << s.wins << ',' << s.ties << ',' << s.losses << '\n';
  }
}

void imprimir_agregados(const std::map<std::string, AggregateStats> &stats_by_algorithm,
                        const std::vector<ExperimentRecipe> &recipes) {
  std::cout << "Agregados normalizados (RPD vs referencia por instancia)\n";
  std::cout << std::string(118, '-') << "\n";
  std::cout << std::left << std::setw(10) << "Algoritmo"
            << std::right << std::setw(8) << "Obs"
            << std::setw(12) << "Media"
            << std::setw(12) << "Mediana"
            << std::setw(12) << "Desv"
            << std::setw(12) << "IQR"
            << std::setw(12) << "P10"
            << std::setw(12) << "P90"
            << std::setw(8) << "W"
            << std::setw(8) << "T"
            << std::setw(8) << "L"
            << "\n";
  std::cout << std::string(118, '-') << "\n";
  for (const auto &recipe : recipes) {
    bool already_reported = false;
    for (const auto &prev : recipes) {
      if (&prev == &recipe) {
        break;
      }
      if (prev.etiqueta == recipe.etiqueta) {
        already_reported = true;
        break;
      }
    }
    if (already_reported) {
      continue;
    }
    auto it = stats_by_algorithm.find(recipe.etiqueta);
    if (it == stats_by_algorithm.end()) {
      continue;
    }
    const AggregateStats &s = it->second;
    std::cout << std::left << std::setw(10) << recipe.etiqueta
              << std::right << std::setw(8) << s.observations
              << std::fixed << std::setprecision(3)
              << std::setw(12) << s.mean
              << std::setw(12) << s.median
              << std::setw(12) << s.stddev
              << std::setw(12) << s.iqr
              << std::setw(12) << s.p10
              << std::setw(12) << s.p90
              << std::setw(8) << s.wins
              << std::setw(8) << s.ties
              << std::setw(8) << s.losses << '\n';
  }
}

std::vector<InstanceAlgorithmSummary>
calcular_resumen_instancia_algoritmo(const std::vector<ExperimentRecord> &resultados) {
  using Key = std::tuple<std::string, std::string>;
  std::map<Key, std::vector<const ExperimentRecord *>> grouped;
  for (const auto &r : resultados) {
    grouped[{r.nombre, r.algoritmo}].push_back(&r);
  }

  std::vector<InstanceAlgorithmSummary> out;
  for (const auto &[key, rows] : grouped) {
    if (rows.empty()) {
      continue;
    }
    std::vector<double> costs;
    std::vector<double> gaps;
    costs.reserve(rows.size());
    gaps.reserve(rows.size());
    for (const auto *row : rows) {
      costs.push_back(row->costo_final);
      if (row->bks > 0.0) {
        gaps.push_back(row->gap_bks);
      }
    }
    std::sort(costs.begin(), costs.end());
    std::sort(gaps.begin(), gaps.end());
    const double mean_cost = std::accumulate(costs.begin(), costs.end(), 0.0) /
                             static_cast<double>(costs.size());

    InstanceAlgorithmSummary s;
    s.instancia = std::get<0>(key);
    s.algoritmo = std::get<1>(key);
    s.n = rows.front()->num_clientes;
    s.m = rows.front()->num_depositos;
    s.observations = static_cast<int>(rows.size());
    s.best_cost = costs.front();
    s.mean_cost = mean_cost;
    s.median_cost = percentile_sorted(costs, 0.5);
    s.std_cost = stddev_from_sorted(costs, mean_cost);
    s.worst_cost = costs.back();
    s.mean_gap = gaps.empty() ? -1.0 : std::accumulate(gaps.begin(), gaps.end(), 0.0) / static_cast<double>(gaps.size());
    s.median_gap = gaps.empty() ? -1.0 : percentile_sorted(gaps, 0.5);
    out.push_back(s);
  }

  std::sort(out.begin(), out.end(), [](const auto &a, const auto &b) {
    if (a.instancia != b.instancia) return a.instancia < b.instancia;
    return a.algoritmo < b.algoritmo;
  });
  return out;
}

std::vector<TargetSummary>
calcular_resumen_targets(const std::vector<ExperimentRecord> &resultados,
                         const std::vector<double> &target_deltas) {
  std::map<std::string, double> best_experimental;
  for (const auto &r : resultados) {
    auto it = best_experimental.find(r.nombre);
    if (it == best_experimental.end()) {
      best_experimental[r.nombre] = r.costo_final;
    } else {
      it->second = std::min(it->second, r.costo_final);
    }
  }

  using Key = std::tuple<std::string, std::string, double>;
  std::map<Key, std::vector<const ExperimentRecord *>> grouped;
  for (const auto &r : resultados) {
    for (double delta : target_deltas) {
      grouped[{r.nombre, r.algoritmo, delta}].push_back(&r);
    }
  }

  std::vector<TargetSummary> out;
  for (const auto &[key, rows] : grouped) {
    if (rows.empty()) {
      continue;
    }
    const std::string &instancia = std::get<0>(key);
    const std::string &algoritmo = std::get<1>(key);
    const double delta = std::get<2>(key);
    const double best_cost = best_experimental[instancia];
    const double target_cost = best_cost * (1.0 + delta);
    std::vector<double> reached_times;
    reached_times.reserve(rows.size());
    for (const auto *row : rows) {
      const auto time_hit = first_time_to_target(*row, target_cost);
      if (time_hit.has_value()) {
        reached_times.push_back(*time_hit);
      }
    }
    std::sort(reached_times.begin(), reached_times.end());

    TargetSummary s;
    s.instancia = instancia;
    s.algoritmo = algoritmo;
    s.n = rows.front()->num_clientes;
    s.m = rows.front()->num_depositos;
    s.delta = delta;
    s.best_experimental_cost = best_cost;
    s.target_cost = target_cost;
    s.observations = static_cast<int>(rows.size());
    s.success_rate_to_target = rows.empty() ? 0.0 :
        static_cast<double>(reached_times.size()) / static_cast<double>(rows.size());
    if (!reached_times.empty()) {
      s.time_to_target = std::accumulate(reached_times.begin(), reached_times.end(), 0.0) /
                         static_cast<double>(reached_times.size());
      s.median_time_to_target = percentile_sorted(reached_times, 0.5);
      s.best_time_to_target = reached_times.front();
    }
    out.push_back(s);
  }

  std::sort(out.begin(), out.end(), [](const auto &a, const auto &b) {
    if (a.instancia != b.instancia) return a.instancia < b.instancia;
    if (a.delta != b.delta) return a.delta < b.delta;
    return a.algoritmo < b.algoritmo;
  });
  return out;
}

void exportar_resumen_instancia_algoritmo(const std::vector<InstanceAlgorithmSummary> &rows,
                                          const fs::path &ruta) {
  std::ofstream f(ruta);
  f << "instancia,algoritmo,n,m,observaciones,best_cost,mean_cost,median_cost,std_cost,worst_cost,mean_gap,median_gap\n";
  for (const auto &row : rows) {
    f << row.instancia << ',' << row.algoritmo << ',' << row.n << ',' << row.m << ','
      << row.observations << ',' << std::fixed << std::setprecision(6)
      << row.best_cost << ',' << row.mean_cost << ',' << row.median_cost << ','
      << row.std_cost << ',' << row.worst_cost << ',' << row.mean_gap << ','
      << row.median_gap << '\n';
  }
}

void exportar_resumen_targets(const std::vector<TargetSummary> &rows, const fs::path &ruta) {
  std::ofstream f(ruta);
  f << "instancia,algoritmo,n,m,target_delta,best_experimental_cost,target_cost,observaciones,success_rate_to_target,time_to_target,median_time_to_target,best_time_to_target\n";
  for (const auto &row : rows) {
    f << row.instancia << ',' << row.algoritmo << ',' << row.n << ',' << row.m << ','
      << std::fixed << std::setprecision(6) << row.delta << ',' << row.best_experimental_cost << ','
      << row.target_cost << ',' << row.observations << ',' << row.success_rate_to_target << ','
      << row.time_to_target << ',' << row.median_time_to_target << ',' << row.best_time_to_target << '\n';
  }
}

} // namespace

static void imprimir_resumen_suite(const std::vector<ExperimentRecord> &resultados,
                                   const std::vector<ExperimentRecipe> &recipes) {
  const int wi = 18, wa = 10, wc = 10, wg = 8, wt = 8;
  std::cout << std::string(90, '-') << "\n";
  std::cout << std::left << std::setw(wi) << "Instancia"
            << std::setw(wa) << "Algoritmo"
            << std::right << std::setw(wc) << "Costo"
            << std::setw(wg) << "Gap%"
            << std::setw(wt) << "CPU(s)"
            << std::setw(8) << "Mast"
            << std::setw(8) << "Reinj"
            << "  Origen\n";
  std::cout << std::string(90, '-') << "\n";
  for (const auto &r : resultados) {
    std::cout << std::left << std::setw(wi) << r.nombre
              << std::setw(wa) << r.algoritmo
              << std::right << std::setw(wc) << static_cast<long long>(r.costo_final);
    if (r.bks > 0) {
      std::cout << std::fixed << std::setprecision(2) << std::setw(wg) << r.gap_bks;
    } else {
      std::cout << std::setw(wg) << "N/A";
    }
    std::cout << std::fixed << std::setprecision(1) << std::setw(wt) << r.tiempo_seg
              << std::setw(8) << experiments::metric_or(r, "master_invocations_total")
              << std::setw(8) << experiments::metric_or(r, "reinyecciones")
              << "  " << experiments::label_or(r, "best_solution_origin", "n/a")
              << experiments::etiqueta_val(r) << "\n";
  }
  std::cout << std::string(90, '-') << "\n";

  imprimir_agregados(calcular_agregados(resultados, recipes), recipes);
}

int main(int argc, char *argv[]) {
  if (argc < 3) {
    std::cerr << "Uso: ./build/run_benchmark <dir_instancias> <bks.csv> [modo] [--size n200] [--time-limit 10] [--profile small_test|paper]\n"
              << "Modos utiles: main_ablation | a3d_eta25 | a3d_eta50 | a3d_eta75 | a3d_eta100 | eta_sweep | eta_top | a2_depot | a2_dr_compare | composite_sweep | reduced_cost_screen | reduced_cost_screen2 | dual_repair_sweep\n";
    return 1;
  }

  const std::string dir_instancias = argv[1];
  const std::string ruta_bks = argv[2];
  BenchmarkCliOptions cli;
  try {
    cli = parse_cli_options(argc, argv);
  } catch (const std::exception &e) {
    std::cerr << e.what() << "\n";
    return 1;
  }
  const std::string &modo = cli.mode;
  const auto base_recipes = experiments::seleccionar_recipes(modo);
  if (base_recipes.empty()) {
    std::cerr << "Modo invalido: '" << modo << "'\n";
    return 1;
  }
  experiments::BenchmarkProfile profile;
  if (!cli.profile_name.empty()) {
    fs::path prof_path = cli.profile_name;
    if (prof_path.extension().empty() && prof_path.parent_path().empty()) {
      prof_path = fs::path("data/profiles") / (cli.profile_name + ".cfg");
    }
    try {
      profile = experiments::leer_benchmark_profile(prof_path);
    } catch (const std::exception &e) {
      std::cerr << e.what() << "\n";
      return 1;
    }
  } else {
    profile = experiments::benchmark_profile_por_defecto();
  }
  if (cli.time_limit_sec.has_value()) {
    profile.time_limit_sec = *cli.time_limit_sec;
  }
  const auto &seeds = profile.seeds;
  std::vector<ExperimentRecipe> recipes;
  recipes.reserve(base_recipes.size() * seeds.size());
  for (const auto &base_recipe : base_recipes) {
    for (std::size_t i = 0; i < seeds.size(); ++i) {
      ExperimentRecipe recipe = base_recipe;
      recipe.seed = seeds[i];
      recipe.replication = static_cast<int>(i) + 1;
      recipe.time_limit_sec_override = profile.time_limit_sec;
      recipe.settings += ";time_limit_sec=" + std::to_string(profile.time_limit_sec);
      recipes.push_back(std::move(recipe));
    }
  }

  auto bks_map = experiments::leer_bks(ruta_bks);
  std::vector<std::string> archivos;
  std::size_t omitidas_sin_bks = 0;
  std::size_t omitidas_por_filtro = 0;
  for (const auto &e : fs::directory_iterator(dir_instancias)) {
    if (e.path().extension() != ".dat") {
      continue;
    }
    const std::string nombre = e.path().filename().string();
    if (!bks_map.empty() && bks_map.find(nombre) == bks_map.end()) {
      ++omitidas_sin_bks;
      continue;
    }
    if (!matches_instance_filter(nombre, cli)) {
      ++omitidas_por_filtro;
      continue;
    }
    archivos.push_back(e.path().string());
  }
  std::sort(archivos.begin(), archivos.end());

  const auto artifacts = experiments::crear_run_artifacts("benchmark", modo);
  std::vector<std::string> cli_args(argv, argv + argc);
  experiments::escribir_metadata_run(artifacts, cli_args, archivos, recipes);
  std::ofstream log(artifacts.logs_dir / "benchmark.log");

  std::ofstream summary_stream(artifacts.summary_csv_path);
  experiments::escribir_cabecera_registros_csv(summary_stream);

  std::ofstream events_stream(artifacts.events_csv_path);
  experiments::escribir_cabecera_eventos_csv(events_stream);

  std::cout << "BKS cargadas: " << bks_map.size() << " instancias\n";
  std::cout << "Instancias:  " << archivos.size() << "\n";
  if (omitidas_sin_bks > 0) {
    std::cout << "Omitidas:    " << omitidas_sin_bks << " sin BKS\n";
  }
  if (omitidas_por_filtro > 0) {
    std::cout << "Filtradas:   " << omitidas_por_filtro << " por tamano\n";
  }
  std::cout << "Modo:        " << modo << "\n";
  std::cout << "Perfil:      " << profile.name
            << "  (time_limit=" << profile.time_limit_sec << "s)\n";
  if (cli.exact_n.has_value()) {
    std::cout << "Tamano:      n=" << *cli.exact_n << "\n";
  }
  std::cout << "Semillas:    " << seeds.size() << " [";
  for (std::size_t i = 0; i < seeds.size(); ++i) {
    if (i > 0) {
      std::cout << ',';
    }
    std::cout << seeds[i];
  }
  std::cout << "]\n";
  std::cout << "Run dir:     " << artifacts.root_dir.string() << "\n\n";

  std::vector<ExperimentRecord> resultados;
  for (std::size_t i = 0; i < archivos.size(); ++i) {
    const std::string nombre = fs::path(archivos[i]).filename().string();
    std::cout << '[' << std::setw(2) << (i + 1) << '/' << archivos.size() << "] "
              << std::left << std::setw(24) << nombre << "\n";
    log << "instance=" << nombre << "\n";
    for (const auto &recipe : recipes) {
      try {
        ExperimentRecord r =
            experiments::ejecutar_receta_en_instancia(archivos[i], bks_map, recipe, artifacts);
        experiments::escribir_registro_csv(summary_stream, r);
        experiments::escribir_eventos_record_csv(events_stream, r);
        {
          double prev_best = r.costo_inicial;
          for (const auto &ev : r.eventos) {
            if (ev.best_cost < prev_best - 1e-9) {
              r.trace_anytime.push_back({ev.elapsed_sec, ev.best_cost});
              prev_best = ev.best_cost;
            }
          }
        }
        r.eventos.clear();
        r.eventos.shrink_to_fit();
        r.master_calls.clear();
        r.master_calls.shrink_to_fit();
        r.historial_mejoras.clear();
        r.historial_mejoras.shrink_to_fit();
        r.historial_diversidad.clear();
        r.historial_diversidad.shrink_to_fit();
        resultados.push_back(std::move(r));
        const ExperimentRecord &printed = resultados.back();
        std::cout << "  - " << std::setw(5) << recipe.etiqueta
                  << " seed=" << std::setw(3) << recipe.seed
                  << " rep=" << std::setw(2) << recipe.replication
                  << " cost=" << std::setw(8) << static_cast<long long>(printed.costo_final)
                  << " cpu=" << std::fixed << std::setprecision(1) << printed.tiempo_seg << 's';
        if (printed.bks > 0) {
          std::cout << " gap=" << std::setprecision(2) << printed.gap_bks << '%';
        }
        if (recipe.familia == "ALNS-SPL") {
          std::cout << " mast=" << experiments::metric_or(printed, "master_invocations_total")
                    << " reinj=" << experiments::metric_or(printed, "reinyecciones")
                    << " origin=" << experiments::label_or(printed, "best_solution_origin", "n/a");
        }
        std::cout << (printed.val_ok ? " VAL:OK"
                                     : " VAL:FAIL" + experiments::etiqueta_val(printed))
                  << "\n";
        log << "  recipe=" << recipe.etiqueta << " seed=" << recipe.seed
            << " replication=" << recipe.replication << " cost=" << r.costo_final
            << " cpu=" << r.tiempo_seg << " detail=" << r.detail_json_relpath << "\n";
      } catch (const std::exception &e) {
        std::cerr << "  - " << recipe.etiqueta << " seed=" << recipe.seed
                  << " rep=" << recipe.replication << " ERROR: " << e.what() << "\n";
        log << "  recipe=" << recipe.etiqueta << " seed=" << recipe.seed
            << " replication=" << recipe.replication << " error=" << e.what() << "\n";
      }
    }
  }

  std::cout << "\n";
  imprimir_resumen_suite(resultados, recipes);
  const fs::path aggregate_csv_path = artifacts.root_dir / "aggregate_summary.csv";
  const fs::path instance_summary_csv_path = artifacts.root_dir / "instance_algorithm_summary.csv";
  const fs::path anytime_summary_csv_path = artifacts.root_dir / "time_to_target_summary.csv";
  exportar_agregados_csv(calcular_agregados(resultados, recipes), aggregate_csv_path);
  exportar_resumen_instancia_algoritmo(calcular_resumen_instancia_algoritmo(resultados),
                                       instance_summary_csv_path);
  exportar_resumen_targets(calcular_resumen_targets(resultados, {0.010, 0.005, 0.001}),
                           anytime_summary_csv_path);
  summary_stream.flush();
  events_stream.flush();
  std::cout << "CSV exportado -> " << artifacts.summary_csv_path.string() << "\n";
  std::cout << "Agregados exportados -> " << aggregate_csv_path.string() << "\n";
  std::cout << "Resumen por instancia -> " << instance_summary_csv_path.string() << "\n";
  std::cout << "Resumen anytime -> " << anytime_summary_csv_path.string() << "\n";
  std::cout << "Eventos exportados -> " << artifacts.events_csv_path.string() << "\n";
  return 0;
}
