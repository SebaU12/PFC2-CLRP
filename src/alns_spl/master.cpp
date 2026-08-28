#include "master.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <fstream>
#include <limits>
#include <numeric>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>

#include "../validador.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace alns_spl {

#ifndef ALNS_SPL_HIGHS_CLI_AVAILABLE
#define ALNS_SPL_HIGHS_CLI_AVAILABLE 0
#endif

namespace {

struct InternalSolveOutcome {
  bool solved = false;
  std::vector<std::size_t> selected_indices;
};

struct HighsRunMetrics {
  double elapsed_sec = 0.0;
  int simplex_iterations = -1;
  int mip_lp_iterations = -1;
  double objective = 0.0;
  double bound = 0.0;
  double gap = 0.0;
  std::string status;
  std::string termination_reason;
};

struct MasterSessionCache {
  bool valid = false;
  std::vector<std::string> ordered_keys;
  std::set<std::string> selected_keys;
  std::filesystem::path dir;
  std::filesystem::path lp_basis_file;
  std::filesystem::path mip_warm_start_file;
};

MasterSessionCache &master_session_cache() {
  static MasterSessionCache cache;
  return cache;
}

void escribir_comando_highs(const std::filesystem::path &dir,
                            const std::string &filename,
                            const std::string &command) {
  std::ofstream out(dir / filename);
  if (!out.is_open()) {
    return;
  }
  out << command << "\n";
}

std::string quote_arg(const std::string &value) {
  return '"' + value + '"';
}

int ejecutar_highs(const std::string &command,
                   const std::filesystem::path &log_path) {
#ifdef _WIN32
  SECURITY_ATTRIBUTES sa;
  sa.nLength = sizeof(sa);
  sa.lpSecurityDescriptor = nullptr;
  sa.bInheritHandle = TRUE;

  HANDLE log_handle = CreateFileA(log_path.string().c_str(), GENERIC_WRITE,
                                  FILE_SHARE_READ | FILE_SHARE_WRITE, &sa,
                                  CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (log_handle == INVALID_HANDLE_VALUE) {
    return -1;
  }

  STARTUPINFOA si;
  ZeroMemory(&si, sizeof(si));
  si.cb = sizeof(si);
  si.dwFlags |= STARTF_USESTDHANDLES;
  si.hStdOutput = log_handle;
  si.hStdError = log_handle;
  si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);

  PROCESS_INFORMATION pi;
  ZeroMemory(&pi, sizeof(pi));
  std::string mutable_command = command;
  const BOOL ok = CreateProcessA(nullptr, mutable_command.data(), nullptr, nullptr,
                                 TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
  if (!ok) {
    CloseHandle(log_handle);
    return -1;
  }

  WaitForSingleObject(pi.hProcess, INFINITE);
  DWORD exit_code = 0;
  GetExitCodeProcess(pi.hProcess, &exit_code);
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  CloseHandle(log_handle);
  return static_cast<int>(exit_code);
#else
  std::string shell_command = command + " > " + quote_arg(log_path.string()) + " 2>&1";
  return std::system(shell_command.c_str());
#endif
}

std::string highs_executable(const MasterConfig &cfg) {
  if (!cfg.highs_executable_override.empty()) {
    return cfg.highs_executable_override;
  }
#if ALNS_SPL_HIGHS_CLI_AVAILABLE
  return ALNS_SPL_HIGHS_EXECUTABLE;
#else
  return "";
#endif
}

bool should_try_highs(const MasterConfig &cfg) {
  if (cfg.backend == MasterBackendKind::InternalExact) {
    return false;
  }
  const std::string exe = highs_executable(cfg);
  return !exe.empty() && std::filesystem::exists(exe);
}

std::filesystem::path crear_directorio_highs_trabajo() {
  const char *override_base = std::getenv("ALNS_SPL_HIGHS_BASE_DIR");
  const auto base = (override_base != nullptr && override_base[0] != '\0')
                        ? std::filesystem::path(override_base)
                        : (std::filesystem::temp_directory_path() / "alns_spl_highs");
  std::filesystem::create_directories(base);
  const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
  const auto unico = base / ("master-" + std::to_string(stamp));
  std::filesystem::create_directories(unico);
  return unico;
}

std::filesystem::path asegurar_directorio_sesion_master() {
  auto &cache = master_session_cache();
  if (!cache.dir.empty() && std::filesystem::exists(cache.dir)) {
    return cache.dir;
  }
  cache.dir = crear_directorio_highs_trabajo();
  cache.lp_basis_file = cache.dir / "master_lp.bas";
  cache.mip_warm_start_file = cache.dir / "master_mip_start.sol";
  return cache.dir;
}

MasterSnapshot incrementalizar_snapshot(const MasterSnapshot &snapshot, MasterSolveResult &resultado) {
  const auto incremental_start = std::chrono::steady_clock::now();
  MasterSnapshot incremental;
  auto &cache = master_session_cache();
  if (!cache.valid || cache.ordered_keys.empty()) {
    return snapshot;
  }

  std::unordered_map<std::string, std::size_t> idx_por_key;
  for (std::size_t i = 0; i < snapshot.columnas.size(); ++i) {
    idx_por_key[snapshot.columnas[i].clave_canonica] = i;
  }

  std::vector<bool> used(snapshot.columnas.size(), false);
  for (const auto &key : cache.ordered_keys) {
    auto it = idx_por_key.find(key);
    if (it == idx_por_key.end()) {
      continue;
    }
    incremental.columnas.push_back(snapshot.columnas[it->second]);
    incremental.indices_originales.push_back(snapshot.indices_originales[it->second]);
    used[it->second] = true;
    resultado.reused_columns += 1;
  }
  for (std::size_t i = 0; i < snapshot.columnas.size(); ++i) {
    if (used[i]) {
      continue;
    }
    incremental.columnas.push_back(snapshot.columnas[i]);
    incremental.indices_originales.push_back(snapshot.indices_originales[i]);
    resultado.added_columns += 1;
  }
  if (resultado.reused_columns > 0) {
    resultado.used_incremental_snapshot = true;
  }
  resultado.incremental_time_sec +=
      std::chrono::duration<double>(std::chrono::steady_clock::now() - incremental_start).count();
  return incremental;
}

void escribir_solucion_warm_start_mip(const MasterSnapshot &snapshot,
                                      const InstanciaLRP &inst,
                                      const std::filesystem::path &sol_path) {
  auto &cache = master_session_cache();
  std::ofstream out(sol_path);
  out << "Model status\nOptimal\n\n";
  out << "# Primal solution values\nFeasible\nObjective 0\n";
  out << "# Columns " << (inst.num_depositos + snapshot.columnas.size()) << "\n";

  std::set<int> depositos_abiertos;
  std::set<std::size_t> columnas_activas;
  for (const auto &key : cache.selected_keys) {
    for (std::size_t i = 0; i < snapshot.columnas.size(); ++i) {
      if (snapshot.columnas[i].clave_canonica == key) {
        depositos_abiertos.insert(snapshot.columnas[i].depot_id);
        columnas_activas.insert(i);
        break;
      }
    }
  }
  for (int dep_id = inst.num_clientes + 1; dep_id <= inst.num_clientes + inst.num_depositos; ++dep_id) {
    out << "y_" << dep_id << ' ' << (depositos_abiertos.count(dep_id) ? 1 : 0) << "\n";
  }
  for (std::size_t i = 0; i < snapshot.columnas.size(); ++i) {
    const bool activa = columnas_activas.count(i) > 0;
    out << "x_" << i << ' ' << (activa ? 1 : 0) << "\n";
  }

  const int total_rows = inst.num_clientes + inst.num_depositos + snapshot.columnas.size();
  out << "# Rows " << total_rows << "\n";
  for (int cliente = 1; cliente <= inst.num_clientes; ++cliente) {
    int cobertura = 0;
    for (std::size_t idx : columnas_activas) {
      const auto &col = snapshot.columnas[idx];
      cobertura += std::find(col.cobertura_clientes.begin(), col.cobertura_clientes.end(), cliente) !=
                          col.cobertura_clientes.end();
    }
    out << "cov_" << cliente << ' ' << cobertura << "\n";
  }
  for (int dep_id = inst.num_clientes + 1; dep_id <= inst.num_clientes + inst.num_depositos; ++dep_id) {
    double lhs = 0.0;
    for (std::size_t idx : columnas_activas) {
      if (snapshot.columnas[idx].depot_id == dep_id) {
        lhs += snapshot.columnas[idx].demanda_total;
      }
    }
    const double rhs = inst.depositos[dep_id - inst.num_clientes - 1].capacidad *
                       (depositos_abiertos.count(dep_id) ? 1.0 : 0.0);
    out << "cap_" << dep_id << ' ' << (lhs - rhs) << "\n";
  }
  for (std::size_t i = 0; i < snapshot.columnas.size(); ++i) {
    const double x = columnas_activas.count(i) ? 1.0 : 0.0;
    const double y = depositos_abiertos.count(snapshot.columnas[i].depot_id) ? 1.0 : 0.0;
    out << "act_" << i << ' ' << (x - y) << "\n";
  }
  out << "\n# Dual solution values\nNone\n\n# Basis\nHiGHS_basis_file v2\nNone\n";
}

HighsRunMetrics parsear_metricas_highs(const std::filesystem::path &log_path) {
  HighsRunMetrics metrics;
  std::ifstream in(log_path);
  if (!in.is_open()) {
    return metrics;
  }

  std::string line;
  while (std::getline(in, line)) {
    auto parse_after = [&](const std::string &needle, double &out) {
      auto pos = line.find(needle);
      if (pos == std::string::npos) {
        return false;
      }
      std::istringstream ss(line.substr(pos + needle.size()));
      ss >> out;
      return !ss.fail();
    };
    if (line.find("Solving LP with useful basis") != std::string::npos) {
      metrics.simplex_iterations = 0;
    }
    auto simplex_pos = line.find("Simplex   iterations:");
    if (simplex_pos != std::string::npos) {
      std::istringstream ss(line.substr(simplex_pos + 22));
      ss >> metrics.simplex_iterations;
    }
    auto mip_pos = line.find("LP iterations     ");
    if (mip_pos != std::string::npos) {
      std::istringstream ss(line.substr(mip_pos + 18));
      ss >> metrics.mip_lp_iterations;
    }
    if (line.rfind("Model status", 0) == 0 || line.rfind("Status", 0) == 0) {
      auto pos = line.find_first_of(": ");
      if (pos != std::string::npos) {
        metrics.status = line.substr(pos + 1);
        while (!metrics.status.empty() && metrics.status.front() == ' ') {
          metrics.status.erase(metrics.status.begin());
        }
      }
    }
    if (parse_after("Objective ", metrics.objective) ||
        parse_after("Objective value:", metrics.objective) ||
        parse_after("Primal bound      ", metrics.objective)) {
    }
    parse_after("Dual bound        ", metrics.bound);
    parse_after("Gap               ", metrics.gap);
    if (line.find("Time limit") != std::string::npos || line.find("Optimal") != std::string::npos ||
        line.find("Infeasible") != std::string::npos) {
      metrics.termination_reason = line;
    }
  }
  return metrics;
}

double parsear_objective_solucion_highs(const std::filesystem::path &sol_path) {
  std::ifstream in(sol_path);
  if (!in.is_open()) {
    return 0.0;
  }
  std::string line;
  while (std::getline(in, line)) {
    if (line.rfind("Objective", 0) == 0) {
      std::istringstream ss(line.substr(9));
      double value = 0.0;
      ss >> value;
      if (!ss.fail()) {
        return value;
      }
    }
  }
  return 0.0;
}

static double compute_entropy_normalized(const std::vector<double> &abs_vals) {
  const double l1 = std::accumulate(abs_vals.begin(), abs_vals.end(), 0.0);
  if (l1 < 1e-12 || abs_vals.empty()) return 0.0;
  double h = 0.0;
  for (double v : abs_vals) {
    const double p = v / l1;
    if (p > 1e-15) h -= p * std::log(p);
  }
  const double max_h = std::log(static_cast<double>(abs_vals.size()));
  return max_h > 1e-12 ? h / max_h : 0.0;
}

static double compute_topk_mass(const std::vector<double> &abs_vals, double pct) {
  if (abs_vals.empty()) return 0.0;
  const double l1 = std::accumulate(abs_vals.begin(), abs_vals.end(), 0.0);
  if (l1 < 1e-12) return 0.0;
  const int k = std::max(1, static_cast<int>(std::ceil(pct * static_cast<double>(abs_vals.size()))));
  std::vector<double> sorted = abs_vals;
  std::partial_sort(sorted.begin(), sorted.begin() + k, sorted.end(), std::greater<double>());
  double top_sum = 0.0;
  for (int i = 0; i < k; ++i) top_sum += sorted[i];
  return top_sum / l1;
}

static void fill_dual_group_stats(const std::vector<double> &duals, std::size_t start,
                                   double &out_mean, double &out_std, double &out_min,
                                   double &out_max, double &out_l1, double &out_l2,
                                   double &out_nonzero_pct, double &out_entropy,
                                   double &out_topk1, double &out_topk2,
                                   double topk1_pct, double topk2_pct,
                                   int &out_positive) {
  std::vector<double> vals;
  vals.reserve(duals.size());
  for (std::size_t i = start; i < duals.size(); ++i) {
    vals.push_back(duals[i]);
    if (duals[i] > 1e-12) out_positive += 1;
  }
  if (vals.empty()) return;
  const double n = static_cast<double>(vals.size());
  out_mean = std::accumulate(vals.begin(), vals.end(), 0.0) / n;
  out_min = *std::min_element(vals.begin(), vals.end());
  out_max = *std::max_element(vals.begin(), vals.end());
  double sq = 0.0;
  for (double v : vals) {
    out_l1 += std::abs(v);
    out_l2 += v * v;
    const double d = v - out_mean;
    sq += d * d;
  }
  out_std = std::sqrt(sq / n);
  out_l2 = std::sqrt(out_l2);
  std::vector<double> abs_vals(vals.size());
  std::transform(vals.begin(), vals.end(), abs_vals.begin(), [](double v) { return std::abs(v); });
  out_nonzero_pct = 100.0 * static_cast<double>(std::count_if(abs_vals.begin(), abs_vals.end(),
                                                               [](double v) { return v > 1e-12; })) / n;
  out_entropy = compute_entropy_normalized(abs_vals);
  out_topk1 = compute_topk_mass(abs_vals, topk1_pct);
  out_topk2 = compute_topk_mass(abs_vals, topk2_pct);
}

void resumir_duales(const std::vector<double> &customer_duals, const std::vector<double> &depot_duals,
                    MasterSolveResult &resultado) {
  fill_dual_group_stats(customer_duals, 1,
                        resultado.dual_customer_mean, resultado.dual_customer_std,
                        resultado.dual_customer_min, resultado.dual_customer_max,
                        resultado.dual_customer_l1, resultado.dual_customer_l2,
                        resultado.dual_customer_nonzero_pct, resultado.dual_customer_entropy,
                        resultado.dual_customer_top10_mass, resultado.dual_customer_top20_mass,
                        0.10, 0.20, resultado.num_positive_duals);
  fill_dual_group_stats(depot_duals, 1,
                        resultado.dual_depot_mean, resultado.dual_depot_std,
                        resultado.dual_depot_min, resultado.dual_depot_max,
                        resultado.dual_depot_l1, resultado.dual_depot_l2,
                        resultado.dual_depot_nonzero_pct, resultado.dual_depot_entropy,
                        resultado.dual_depot_top1_mass, resultado.dual_depot_top2_mass,
                        0.10, 0.25, resultado.num_positive_duals);
}

void escribir_modelo_lp(const MasterSnapshot &snapshot, const InstanciaLRP &inst,
                        const std::filesystem::path &lp_path, bool binario) {
  std::ofstream out(lp_path);
  out << "Minimize\n";
  out << " obj:";

  bool first = true;
  for (int dep_id = inst.num_clientes + 1; dep_id <= inst.num_clientes + inst.num_depositos; ++dep_id) {
    const double costo = inst.depositos[dep_id - inst.num_clientes - 1].costo_apertura;
    out << (first ? " " : " + ") << costo << " y_" << dep_id;
    first = false;
  }
  for (std::size_t i = 0; i < snapshot.columnas.size(); ++i) {
    out << (first ? " " : " + ") << snapshot.columnas[i].costo_ruta << " x_" << i;
    first = false;
  }
  out << "\nSubject To\n";

  for (int cliente = 1; cliente <= inst.num_clientes; ++cliente) {
    out << " cov_" << cliente << ":";
    bool any = false;
    for (std::size_t i = 0; i < snapshot.columnas.size(); ++i) {
      const auto &col = snapshot.columnas[i];
      if (std::find(col.cobertura_clientes.begin(), col.cobertura_clientes.end(), cliente) !=
          col.cobertura_clientes.end()) {
        out << (any ? " + " : " ") << "x_" << i;
        any = true;
      }
    }
    out << " >= 1\n";
  }

  for (int dep_id = inst.num_clientes + 1; dep_id <= inst.num_clientes + inst.num_depositos; ++dep_id) {
    out << " cap_" << dep_id << ":";
    bool any = false;
    for (std::size_t i = 0; i < snapshot.columnas.size(); ++i) {
      const auto &col = snapshot.columnas[i];
      if (col.depot_id == dep_id) {
        out << (any ? " + " : " ") << col.demanda_total << " x_" << i;
        any = true;
      }
    }
    if (!any) {
      out << " 0";
    }
    out << " - " << inst.depositos[dep_id - inst.num_clientes - 1].capacidad << " y_" << dep_id
        << " <= 0\n";
  }

  for (std::size_t i = 0; i < snapshot.columnas.size(); ++i) {
    out << " act_" << i << ": x_" << i << " - y_" << snapshot.columnas[i].depot_id << " <= 0\n";
  }

  if (binario) {
    out << "Binary\n";
    for (int dep_id = inst.num_clientes + 1; dep_id <= inst.num_clientes + inst.num_depositos; ++dep_id) {
      out << " y_" << dep_id << "\n";
    }
    for (std::size_t i = 0; i < snapshot.columnas.size(); ++i) {
      out << " x_" << i << "\n";
    }
  } else {
    out << "Bounds\n";
    for (int dep_id = inst.num_clientes + 1; dep_id <= inst.num_clientes + inst.num_depositos; ++dep_id) {
      out << " 0 <= y_" << dep_id << " <= 1\n";
    }
    for (std::size_t i = 0; i < snapshot.columnas.size(); ++i) {
      out << " 0 <= x_" << i << " <= 1\n";
    }
  }
  out << "End\n";
}

bool parsear_primal_lp_highs(const std::filesystem::path &sol_path, const InstanciaLRP &inst,
                             std::size_t num_columns,
                             std::vector<double> &depot_open_values,
                             std::vector<double> &column_values,
                             std::string &mensaje) {
  std::ifstream in(sol_path);
  if (!in.is_open()) {
    mensaje = "HiGHS no genero archivo de solucion LP";
    return false;
  }
  depot_open_values.assign(inst.num_clientes + inst.num_depositos + 1, 0.0);
  column_values.assign(num_columns, 0.0);
  std::string line;
  bool feasible = false;
  bool in_columns = false;
  while (std::getline(in, line)) {
    if (line == "Feasible") {
      feasible = true;
      continue;
    }
    if (line.rfind("# Columns", 0) == 0) {
      in_columns = true;
      continue;
    }
    if (line.rfind("# Rows", 0) == 0) {
      break;
    }
    if (!in_columns || line.empty() || line[0] == '#') {
      continue;
    }
    std::istringstream ss(line);
    std::string name;
    double value = 0.0;
    if (!(ss >> name >> value)) {
      continue;
    }
    if (name.rfind("y_", 0) == 0) {
      const int dep_id = std::stoi(name.substr(2));
      if (dep_id >= inst.num_clientes + 1 && dep_id <= inst.num_clientes + inst.num_depositos) {
        depot_open_values[dep_id] = value;
      }
    } else if (name.rfind("x_", 0) == 0) {
      const std::size_t idx = static_cast<std::size_t>(std::stoul(name.substr(2)));
      if (idx < column_values.size()) {
        column_values[idx] = value;
      }
    }
  }
  if (!feasible) {
    mensaje = "HiGHS no reporto una solucion LP factible";
    return false;
  }
  return true;
}

bool parsear_duales_highs(const std::filesystem::path &sol_path, const InstanciaLRP &inst,
                          std::size_t num_columns,
                          std::vector<double> &customer_duals,
                          std::vector<double> &depot_duals,
                          std::vector<double> &act_duals,
                          std::string &mensaje) {
  std::ifstream in(sol_path);
  if (!in.is_open()) {
    mensaje = "HiGHS no genero archivo de duales LP";
    return false;
  }

  customer_duals.assign(inst.num_clientes + 1, 0.0);
  depot_duals.assign(inst.num_clientes + inst.num_depositos + 1, 0.0);
  act_duals.assign(num_columns, 0.0);

  std::string line;
  bool dual_feasible = false;
  bool in_dual_rows = false;
  bool in_dual_section = false;
  while (std::getline(in, line)) {
    if (line == "# Dual solution values") {
      in_dual_section = true;
      in_dual_rows = false;
      continue;
    }
    if (!in_dual_section) {
      continue;
    }
    if (line == "Feasible") {
      dual_feasible = true;
      continue;
    }
    if (line.rfind("# Rows", 0) == 0) {
      in_dual_rows = true;
      continue;
    }
    if (line.rfind("# Basis", 0) == 0) {
      break;
    }
    if (!in_dual_rows || line.empty() || line[0] == '#') {
      continue;
    }

    std::istringstream ss(line);
    std::string name;
    double value = 0.0;
    if (!(ss >> name >> value)) {
      continue;
    }

    if (name.rfind("cov_", 0) == 0) {
      int cliente = std::stoi(name.substr(4));
      if (cliente >= 1 && cliente <= inst.num_clientes) {
        customer_duals[cliente] = value;
      }
    } else if (name.rfind("cap_", 0) == 0) {
      int dep_id = std::stoi(name.substr(4));
      if (dep_id >= inst.num_clientes + 1 && dep_id <= inst.num_clientes + inst.num_depositos) {
        depot_duals[dep_id] = value;
      }
    } else if (name.rfind("act_", 0) == 0) {
      std::size_t idx = static_cast<std::size_t>(std::stoul(name.substr(4)));
      if (idx < act_duals.size()) {
        act_duals[idx] = value;
      }
    }
  }

  if (!dual_feasible) {
    mensaje = "HiGHS no reporto duales factibles para la relajacion LP";
    return false;
  }
  return true;
}

bool resolver_relajacion_lp_highs(const MasterSnapshot &snapshot, const Matriz &mat,
                                  const InstanciaLRP &inst, const MasterConfig &cfg,
                                  MasterSolveResult &resultado) {
  (void)mat;
  resultado.num_columns = static_cast<int>(snapshot.columnas.size());
  const std::string exe = highs_executable(cfg);
  if (exe.empty() || !std::filesystem::exists(exe)) {
    resultado.mensaje = "No hay ejecutable de HiGHS configurado para la relajacion LP";
    return false;
  }

  const auto dir = asegurar_directorio_sesion_master();
  const auto lp = dir / "master_relax.lp";
  const auto sol = dir / "master_relax.sol";
  const auto log = dir / "master_relax.log";
  const auto write_start = std::chrono::steady_clock::now();
  escribir_modelo_lp(snapshot, inst, lp, false);
  resultado.lp_model_write_time_sec +=
      std::chrono::duration<double>(std::chrono::steady_clock::now() - write_start).count();

  std::ostringstream cmd;
  cmd << quote_arg(exe)
      << " --model_file " << quote_arg(lp.string())
      << " --solution_file " << quote_arg(sol.string())
      << " --solver simplex"
      << " --time_limit " << cfg.highs_time_limit_seg
      << " --random_seed " << cfg.highs_random_seed
      << " --parallel off";
  auto &cache = master_session_cache();
  if (resultado.used_incremental_snapshot && resultado.reused_columns == snapshot.columnas.size() &&
      !cache.lp_basis_file.empty() && std::filesystem::exists(cache.lp_basis_file)) {
    cmd << " --read_basis_file " << quote_arg(cache.lp_basis_file.string());
    resultado.used_warm_start = true;
  }
  cmd << " --write_basis_file " << quote_arg(cache.lp_basis_file.string());
  escribir_comando_highs(dir, "master_relax.command.txt", cmd.str());
  const auto start = std::chrono::steady_clock::now();
  const int rc = ejecutar_highs(cmd.str(), log);
  resultado.lp_solve_time_sec =
      std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
  if (rc != 0) {
    resultado.mensaje = "La relajacion LP con HiGHS devolvio codigo distinto de cero";
    return false;
  }

  std::vector<double> customer_duals;
  std::vector<double> depot_duals;
  std::vector<double> act_duals;
  const auto parse_start = std::chrono::steady_clock::now();
  const bool ok = parsear_duales_highs(sol, inst, snapshot.columnas.size(), customer_duals,
                                       depot_duals, act_duals, resultado.mensaje);
  if (!ok) {
    resultado.lp_parse_time_sec +=
        std::chrono::duration<double>(std::chrono::steady_clock::now() - parse_start).count();
    return false;
  }

  const HighsRunMetrics metrics = parsear_metricas_highs(log);
  resultado.lp_parse_time_sec +=
      std::chrono::duration<double>(std::chrono::steady_clock::now() - parse_start).count();
  resultado.lp_simplex_iterations = metrics.simplex_iterations;
  resultado.lp_status = metrics.status;
  resultado.termination_reason = metrics.termination_reason;
  resultado.lp_objective = parsear_objective_solucion_highs(sol);
  if (std::abs(resultado.lp_objective) <= 1e-12) {
    resultado.lp_objective = metrics.objective;
  }

  resultado.customer_duals = std::move(customer_duals);
  resultado.depot_duals = std::move(depot_duals);
  resultado.act_duals = std::move(act_duals);
  resultado.lp_duals_valid = true;
  parsear_primal_lp_highs(sol, inst, snapshot.columnas.size(), resultado.lp_depot_open_values,
                          resultado.lp_column_values, resultado.mensaje);
  resultado.depot_capacity_slacks.assign(inst.num_clientes + inst.num_depositos + 1, 0.0);
  resultado.exact_route_reduced_costs.assign(snapshot.columnas.size(), 0.0);
  for (std::size_t i = 0; i < snapshot.columnas.size(); ++i) {
    const auto &col = snapshot.columnas[i];
    double sum_pi = 0.0;
    for (int cliente : col.cobertura_clientes) {
      if (cliente >= 1 && cliente < static_cast<int>(resultado.customer_duals.size())) {
        sum_pi += resultado.customer_duals[cliente];
      }
    }
    const double mu = col.depot_id >= 0 && col.depot_id < static_cast<int>(resultado.depot_duals.size())
                          ? resultado.depot_duals[col.depot_id]
                          : 0.0;
    const double alpha = i < resultado.act_duals.size() ? resultado.act_duals[i] : 0.0;
    resultado.exact_route_reduced_costs[i] =
        col.costo_ruta - sum_pi - col.demanda_total * mu - alpha;
  }
  for (int dep_id = inst.num_clientes + 1; dep_id <= inst.num_clientes + inst.num_depositos; ++dep_id) {
    double load = 0.0;
    for (std::size_t i = 0; i < snapshot.columnas.size(); ++i) {
      if (snapshot.columnas[i].depot_id == dep_id) {
        load += snapshot.columnas[i].demanda_total * resultado.lp_column_values[i];
      }
    }
    const double y = dep_id < static_cast<int>(resultado.lp_depot_open_values.size())
                         ? resultado.lp_depot_open_values[dep_id]
                         : 0.0;
    const double cap = inst.depositos[dep_id - inst.num_clientes - 1].capacidad;
    resultado.depot_capacity_slacks[dep_id] = cap * y - load;
  }
  resumir_duales(resultado.customer_duals, resultado.depot_duals, resultado);
  return true;
}

InternalSolveOutcome resolver_master_interno_exacto(const MasterSnapshot &snapshot,
                                                     const InstanciaLRP &inst,
                                                     const MasterConfig &cfg) {
  InternalSolveOutcome out;
  const std::size_t n = snapshot.columnas.size();
  std::vector<std::vector<std::size_t>> columnas_por_cliente(inst.num_clientes + 1);
  for (std::size_t idx = 0; idx < n; ++idx) {
    for (int cliente : snapshot.columnas[idx].cobertura_clientes) {
      columnas_por_cliente[cliente].push_back(idx);
    }
  }

  std::vector<int> cobertura(inst.num_clientes + 1, 0);
  std::vector<double> carga_por_deposito(inst.num_clientes + inst.num_depositos + 1, 0.0);
  std::vector<bool> deposito_abierto(inst.num_clientes + inst.num_depositos + 1, false);
  std::vector<bool> seleccionado(n, false);
  std::vector<std::size_t> actual;
  std::vector<std::size_t> mejor;
  double mejor_costo = std::numeric_limits<double>::infinity();
  std::size_t nodos = 0;

  auto costo_actual = [&]() {
    double costo = 0.0;
    for (std::size_t idx : actual) {
      costo += snapshot.columnas[idx].costo_ruta;
    }
    for (int dep_id = inst.num_clientes + 1; dep_id <= inst.num_clientes + inst.num_depositos; ++dep_id) {
      if (deposito_abierto[dep_id]) {
        costo += inst.depositos[dep_id - inst.num_clientes - 1].costo_apertura;
      }
    }
    return costo;
  };

  std::function<void()> buscar = [&]() {
    if (++nodos > cfg.max_nodos_busqueda) {
      return;
    }

    const double costo = costo_actual();
    if (costo >= mejor_costo - 1e-9) {
      return;
    }

    int cliente_objetivo = -1;
    std::size_t menor_candidatos = std::numeric_limits<std::size_t>::max();
    for (int cliente = 1; cliente <= inst.num_clientes; ++cliente) {
      if (cobertura[cliente] > 0) {
        continue;
      }
      std::size_t candidatos_viables = 0;
      for (std::size_t idx : columnas_por_cliente[cliente]) {
        const auto &columna = snapshot.columnas[idx];
        const auto &dep = inst.depositos[columna.depot_id - inst.num_clientes - 1];
        if (seleccionado[idx]) {
          ++candidatos_viables;
          continue;
        }
        if (carga_por_deposito[columna.depot_id] + columna.demanda_total <= dep.capacidad + 1e-9) {
          ++candidatos_viables;
        }
      }
      if (candidatos_viables == 0) {
        return;
      }
      if (candidatos_viables < menor_candidatos) {
        menor_candidatos = candidatos_viables;
        cliente_objetivo = cliente;
      }
    }

    if (cliente_objetivo == -1) {
      mejor_costo = costo;
      mejor = actual;
      return;
    }

    std::vector<std::size_t> candidatos = columnas_por_cliente[cliente_objetivo];
    std::sort(candidatos.begin(), candidatos.end(), [&](std::size_t a, std::size_t b) {
      const auto &ca = snapshot.columnas[a];
      const auto &cb = snapshot.columnas[b];
      const double extra_a = ca.costo_ruta +
                             (deposito_abierto[ca.depot_id] ? 0.0
                                                             : inst.depositos[ca.depot_id - inst.num_clientes - 1].costo_apertura);
      const double extra_b = cb.costo_ruta +
                             (deposito_abierto[cb.depot_id] ? 0.0
                                                             : inst.depositos[cb.depot_id - inst.num_clientes - 1].costo_apertura);
      return extra_a < extra_b;
    });

    for (std::size_t idx : candidatos) {
      if (seleccionado[idx]) {
        continue;
      }
      const auto &columna = snapshot.columnas[idx];
      const auto &dep = inst.depositos[columna.depot_id - inst.num_clientes - 1];
      if (carga_por_deposito[columna.depot_id] + columna.demanda_total > dep.capacidad + 1e-9) {
        continue;
      }

      seleccionado[idx] = true;
      actual.push_back(idx);
      const bool abrir_dep = !deposito_abierto[columna.depot_id];
      deposito_abierto[columna.depot_id] = true;
      carga_por_deposito[columna.depot_id] += columna.demanda_total;
      for (int cliente : columna.cobertura_clientes) {
        ++cobertura[cliente];
      }

      buscar();

      for (int cliente : columna.cobertura_clientes) {
        --cobertura[cliente];
      }
      carga_por_deposito[columna.depot_id] -= columna.demanda_total;
      if (abrir_dep) {
        deposito_abierto[columna.depot_id] = false;
      }
      actual.pop_back();
      seleccionado[idx] = false;
    }
  };

  buscar();
  out.solved = !mejor.empty();
  out.selected_indices = std::move(mejor);
  return out;
}

bool parsear_solucion_highs(const std::filesystem::path &sol_path,
                            std::vector<std::size_t> &selected_indices,
                            std::string &mensaje) {
  std::ifstream in(sol_path);
  if (!in.is_open()) {
    mensaje = "HiGHS no genero archivo de solucion";
    return false;
  }

  std::string line;
  bool feasible = false;
  bool in_columns = false;
  while (std::getline(in, line)) {
    if (line == "Feasible") {
      feasible = true;
      continue;
    }
    if (line.rfind("# Columns", 0) == 0) {
      in_columns = true;
      continue;
    }
    if (line.rfind("# Rows", 0) == 0) {
      in_columns = false;
      continue;
    }
    if (!in_columns || line.empty() || line[0] == '#') {
      continue;
    }

    std::istringstream ss(line);
    std::string name;
    double value = 0.0;
    if (!(ss >> name >> value)) {
      continue;
    }
    if (name.rfind("x_", 0) != 0 || value < 0.5) {
      continue;
    }
    selected_indices.push_back(static_cast<std::size_t>(std::stoul(name.substr(2))));
  }

  if (!feasible) {
    mensaje = "HiGHS no reporto una solucion factible";
    return false;
  }
  return true;
}

MasterSolveResult resolver_master_highs_cli(const MasterSnapshot &snapshot, const Matriz &mat,
                                             const InstanciaLRP &inst, const MasterConfig &cfg) {
  MasterSolveResult resultado(mat, inst);
  resultado.backend_name = "highs-cli";
  resultado.num_columns = static_cast<int>(snapshot.columnas.size());

  const std::string exe = highs_executable(cfg);
  if (exe.empty() || !std::filesystem::exists(exe)) {
    resultado.mensaje = "No hay ejecutable de HiGHS configurado";
    return resultado;
  }

  const auto dir = asegurar_directorio_sesion_master();
  const auto lp = dir / "master.lp";
  const auto sol = dir / "master.sol";
  const auto log = dir / "master.log";
  const auto write_start = std::chrono::steady_clock::now();
  escribir_modelo_lp(snapshot, inst, lp, true);
  resultado.mip_model_write_time_sec +=
      std::chrono::duration<double>(std::chrono::steady_clock::now() - write_start).count();

  std::ostringstream cmd;
  cmd << quote_arg(exe)
      << " --model_file " << quote_arg(lp.string())
      << " --solution_file " << quote_arg(sol.string())
      << " --time_limit " << cfg.highs_time_limit_seg
      << " --random_seed " << cfg.highs_random_seed
      << " --parallel off";
  auto &cache = master_session_cache();
  if (cache.valid && !cache.selected_keys.empty()) {
    const auto warm_start_write_start = std::chrono::steady_clock::now();
    escribir_solucion_warm_start_mip(snapshot, inst, cache.mip_warm_start_file);
    resultado.mip_warm_start_write_time_sec +=
        std::chrono::duration<double>(std::chrono::steady_clock::now() - warm_start_write_start).count();
    cmd << " --read_solution_file " << quote_arg(cache.mip_warm_start_file.string());
    resultado.used_warm_start = true;
  }
  escribir_comando_highs(dir, "master.command.txt", cmd.str());
  const auto start = std::chrono::steady_clock::now();
  const int rc = ejecutar_highs(cmd.str(), log);
  resultado.mip_solve_time_sec =
      std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
  if (rc != 0) {
    resultado.mensaje = "La ejecucion de HiGHS devolvio codigo distinto de cero";
    return resultado;
  }

  std::vector<std::size_t> selected;
  const auto parse_start = std::chrono::steady_clock::now();
  if (!parsear_solucion_highs(sol, selected, resultado.mensaje)) {
    resultado.mip_parse_time_sec +=
        std::chrono::duration<double>(std::chrono::steady_clock::now() - parse_start).count();
    return resultado;
  }

  const HighsRunMetrics metrics = parsear_metricas_highs(log);
  const double mip_solve_time_sec = resultado.mip_solve_time_sec;
  const double mip_model_write_time_sec = resultado.mip_model_write_time_sec;
  const double mip_warm_start_write_time_sec = resultado.mip_warm_start_write_time_sec;
  const bool used_warm_start = resultado.used_warm_start;
  resultado = decodificar_seleccion_master(snapshot.columnas, selected, mat, inst);
  resultado.backend_name = "highs-cli";
  resultado.used_fallback = false;
  resultado.used_warm_start = used_warm_start || (cache.valid && !cache.selected_keys.empty());
  resultado.mip_solve_time_sec = mip_solve_time_sec;
  resultado.mip_model_write_time_sec = mip_model_write_time_sec;
  resultado.mip_warm_start_write_time_sec = mip_warm_start_write_time_sec;
  resultado.mip_lp_iterations = metrics.mip_lp_iterations;
  resultado.mip_status = metrics.status;
  resultado.termination_reason = metrics.termination_reason;
  resultado.mip_objective = parsear_objective_solucion_highs(sol);
  if (std::abs(resultado.mip_objective) <= 1e-12) {
    resultado.mip_objective = metrics.objective;
  }
  resultado.mip_bound = metrics.bound;
  resultado.mip_gap = metrics.gap;
  resultado.mip_parse_time_sec +=
      std::chrono::duration<double>(std::chrono::steady_clock::now() - parse_start).count();
  return resultado;
}

double costo_ruta_actual(const Ruta &ruta, const EstadoLRP &estado) {
  if (ruta.clientes.empty()) {
    return 0.0;
  }

  const int idx_dep = ruta.id_deposito - 1;
  double costo = estado.datos->F;
  costo += (*estado.matriz)[idx_dep][ruta.clientes.front() - 1];
  for (int i = 0; i + 1 < static_cast<int>(ruta.clientes.size()); ++i) {
    costo += (*estado.matriz)[ruta.clientes[i] - 1][ruta.clientes[i + 1] - 1];
  }
  costo += (*estado.matriz)[ruta.clientes.back() - 1][idx_dep];
  return costo;
}

double penalizacion_remover_cliente(const Ruta &ruta, int pos, const EstadoLRP &estado) {
  Ruta sin_cliente = ruta;
  sin_cliente.clientes.erase(sin_cliente.clientes.begin() + pos);
  return costo_ruta_actual(ruta, estado) - costo_ruta_actual(sin_cliente, estado);
}

std::vector<int> clientes_faltantes(const EstadoLRP &estado) {
  std::vector<int> frecuencia(estado.datos->num_clientes + 1, 0);
  for (const auto &[dep_id, lista] : estado.rutas) {
    (void)dep_id;
    for (const auto &ruta : lista) {
      for (int cliente : ruta.clientes) {
        if (cliente >= 1 && cliente <= estado.datos->num_clientes) {
          ++frecuencia[cliente];
        }
      }
    }
  }

  std::vector<int> faltantes;
  for (int cliente = 1; cliente <= estado.datos->num_clientes; ++cliente) {
    if (frecuencia[cliente] == 0) {
      faltantes.push_back(cliente);
    }
  }
  return faltantes;
}

std::vector<std::string> claves_rutas_estado(const EstadoLRP &estado) {
  std::vector<std::string> claves;
  for (const auto &[dep_id, lista] : estado.rutas) {
    for (const auto &ruta : lista) {
      if (!ruta.clientes.empty()) {
        claves.push_back(build_route_key(dep_id, ruta.clientes));
      }
    }
  }
  return claves;
}

bool cliente_cubierto_en_snapshot(const std::vector<RouteColumn> &columnas, int cliente) {
  return std::any_of(columnas.begin(), columnas.end(), [&](const RouteColumn &columna) {
    return std::find(columna.cobertura_clientes.begin(), columna.cobertura_clientes.end(),
                     cliente) != columna.cobertura_clientes.end();
  });
}

} // namespace

MasterSnapshot construir_snapshot_master(const RoutePool &pool,
                                         const EstadoLRP &estado_protegido,
                                         const MasterConfig &cfg) {
  MasterSnapshot snapshot;
  const auto &columnas_pool = pool.columnas();
  if (columnas_pool.empty()) {
    return snapshot;
  }

  const std::vector<std::string> protegidas = claves_rutas_estado(estado_protegido);
  std::set<std::string> claves_protegidas(protegidas.begin(), protegidas.end());
  std::vector<std::size_t> prioridad;
  std::vector<std::size_t> restantes;

  for (std::size_t i = 0; i < columnas_pool.size(); ++i) {
    if (claves_protegidas.count(columnas_pool[i].clave_canonica) > 0) {
      prioridad.push_back(i);
    } else {
      restantes.push_back(i);
    }
  }

  std::sort(restantes.begin(), restantes.end(), [&](std::size_t a, std::size_t b) {
    const auto &ca = columnas_pool[a];
    const auto &cb = columnas_pool[b];
    const double score_a = ca.costo_ruta / static_cast<double>(ca.cobertura_clientes.size());
    const double score_b = cb.costo_ruta / static_cast<double>(cb.cobertura_clientes.size());
    if (std::abs(score_a - score_b) > 1e-9) {
      return score_a < score_b;
    }
    return ca.costo_ruta < cb.costo_ruta;
  });

  const std::size_t limite = std::max(cfg.max_columnas_snapshot, prioridad.size());
  std::vector<std::size_t> elegidas = prioridad;
  for (std::size_t idx : restantes) {
    if (elegidas.size() >= limite) {
      break;
    }
    elegidas.push_back(idx);
  }

  std::sort(elegidas.begin(), elegidas.end());
  for (std::size_t idx : elegidas) {
    snapshot.indices_originales.push_back(idx);
    snapshot.columnas.push_back(columnas_pool[idx]);
  }

  return snapshot;
}

bool normalizar_estado_master(EstadoLRP &estado) {
  struct Ocurrencia {
    int dep_id = 0;
    std::size_t ruta_idx = 0;
    int pos = 0;
    double penalizacion = 0.0;
  };

  std::unordered_map<int, std::vector<Ocurrencia>> ocurrencias;
  for (auto &[dep_id, lista] : estado.rutas) {
    for (std::size_t ruta_idx = 0; ruta_idx < lista.size(); ++ruta_idx) {
      auto &ruta = lista[ruta_idx];
      for (int pos = 0; pos < static_cast<int>(ruta.clientes.size()); ++pos) {
        int cliente = ruta.clientes[pos];
        ocurrencias[cliente].push_back(
            {dep_id, ruta_idx, pos, penalizacion_remover_cliente(ruta, pos, estado)});
      }
    }
  }

  for (auto &[cliente, lista] : ocurrencias) {
    (void)cliente;
    if (lista.size() <= 1) {
      continue;
    }

    auto keep_it = std::max_element(lista.begin(), lista.end(),
                                    [](const Ocurrencia &a, const Ocurrencia &b) {
                                      return a.penalizacion < b.penalizacion;
                                    });
    for (const auto &oc : lista) {
      if (&oc == &(*keep_it)) {
        continue;
      }
      auto &ruta = estado.rutas[oc.dep_id][oc.ruta_idx];
      auto pos_it = std::find(ruta.clientes.begin(), ruta.clientes.end(), cliente);
      if (pos_it != ruta.clientes.end()) {
        ruta.clientes.erase(pos_it);
      }
    }
  }

  std::vector<int> depositos_activos;
  for (auto &[dep_id, lista] : estado.rutas) {
    lista.erase(std::remove_if(lista.begin(), lista.end(),
                               [](const Ruta &ruta) { return ruta.clientes.empty(); }),
                lista.end());
    if (!lista.empty()) {
      depositos_activos.push_back(dep_id);
    }
  }

  std::sort(depositos_activos.begin(), depositos_activos.end());
  estado.depositos_abiertos = depositos_activos;
  estado.no_asignados = clientes_faltantes(estado);
  return estado.no_asignados.empty();
}

MasterSolveResult decodificar_seleccion_master(const std::vector<RouteColumn> &columnas,
                                               const std::vector<std::size_t> &selected_indices,
                                               const Matriz &mat,
                                               const InstanciaLRP &inst) {
  const auto decode_start = std::chrono::steady_clock::now();
  MasterSolveResult result(mat, inst);
  result.selected_indices = selected_indices;

  Rutas rutas;
  std::set<int> depositos;
  for (std::size_t idx : selected_indices) {
    if (idx >= columnas.size()) {
      result.mensaje = "Indice de columna fuera de rango en la decodificacion";
      return result;
    }
    const auto &columna = columnas[idx];
    rutas[columna.depot_id].push_back(columna.a_ruta());
    depositos.insert(columna.depot_id);
    result.costo_snapshot += columna.costo_ruta;
  }

  for (int dep_id : depositos) {
    result.costo_snapshot += inst.depositos[dep_id - inst.num_clientes - 1].costo_apertura;
  }
  result.num_active_columns = static_cast<int>(selected_indices.size());
  result.num_open_depots = static_cast<int>(depositos.size());

  result.estado_decodificado = EstadoLRP(rutas, std::vector<int>(depositos.begin(), depositos.end()),
                                         {}, mat, inst);
  const bool cobertura_completa = normalizar_estado_master(result.estado_decodificado);
  result.normalized = true;
  result.decode_time_sec =
      std::chrono::duration<double>(std::chrono::steady_clock::now() - decode_start).count();

  const auto validation_start = std::chrono::steady_clock::now();
  const auto validacion = validar_solucion(result.estado_decodificado, false);
  result.validation_time_sec =
      std::chrono::duration<double>(std::chrono::steady_clock::now() - validation_start).count();
  result.snapshot_feasible = true;
  result.decoded_valid = cobertura_completa && validacion.factible;
  result.solved = validacion.factible;
  if (!cobertura_completa) {
    result.mensaje = "La solucion del master dejo clientes sin cobertura tras la limpieza";
  } else if (!validacion.factible) {
    result.mensaje = "La solucion decodificada del master no paso la validacion";
  }
  return result;
}

MasterSolveResult resolver_master_postproceso(const MasterSnapshot &snapshot,
                                              const Matriz &mat,
                                              const InstanciaLRP &inst,
                                              const MasterConfig &cfg) {
  MasterSolveResult resultado(mat, inst);
  resultado.backend_name = "internal-exact";
  resultado.used_fallback = false;

  if (snapshot.columnas.empty()) {
    resultado.mensaje = "Snapshot vacio para el master";
    return resultado;
  }

  for (int cliente = 1; cliente <= inst.num_clientes; ++cliente) {
    if (!cliente_cubierto_en_snapshot(snapshot.columnas, cliente)) {
      resultado.mensaje = "El snapshot no cubre a todos los clientes";
      return resultado;
    }
  }
  resultado.snapshot_feasible = true;

  const MasterSnapshot snapshot_incremental = incrementalizar_snapshot(snapshot, resultado);
  resultado.num_columns = static_cast<int>(snapshot_incremental.columnas.size());

  const bool highs_disponible = should_try_highs(cfg);
  if (highs_disponible) {
    resolver_relajacion_lp_highs(snapshot_incremental, mat, inst, cfg, resultado);
  }

  if (highs_disponible) {
    MasterSolveResult highs = resolver_master_highs_cli(snapshot_incremental, mat, inst, cfg);
    highs.customer_duals = resultado.customer_duals;
    highs.depot_duals = resultado.depot_duals;
    highs.lp_duals_valid = resultado.lp_duals_valid;
    highs.lp_status = resultado.lp_status;
    highs.lp_optimal = resultado.lp_duals_valid;
    highs.master_call_reason = resultado.master_call_reason;
    highs.used_incremental_snapshot = resultado.used_incremental_snapshot;
    highs.reused_columns = resultado.reused_columns;
    highs.added_columns = resultado.added_columns;
    highs.lp_solve_time_sec = resultado.lp_solve_time_sec;
    highs.lp_simplex_iterations = resultado.lp_simplex_iterations;
    highs.lp_objective = resultado.lp_objective;
    highs.num_positive_duals = resultado.num_positive_duals;
    highs.dual_customer_mean = resultado.dual_customer_mean;
    highs.dual_customer_std = resultado.dual_customer_std;
    highs.dual_customer_max = resultado.dual_customer_max;
    highs.dual_customer_min = resultado.dual_customer_min;
    highs.dual_customer_l1 = resultado.dual_customer_l1;
    highs.dual_customer_l2 = resultado.dual_customer_l2;
    highs.dual_customer_nonzero_pct = resultado.dual_customer_nonzero_pct;
    highs.dual_customer_entropy = resultado.dual_customer_entropy;
    highs.dual_customer_top10_mass = resultado.dual_customer_top10_mass;
    highs.dual_customer_top20_mass = resultado.dual_customer_top20_mass;
    highs.dual_depot_mean = resultado.dual_depot_mean;
    highs.dual_depot_std = resultado.dual_depot_std;
    highs.dual_depot_max = resultado.dual_depot_max;
    highs.dual_depot_min = resultado.dual_depot_min;
    highs.dual_depot_l1 = resultado.dual_depot_l1;
    highs.dual_depot_l2 = resultado.dual_depot_l2;
    highs.dual_depot_nonzero_pct = resultado.dual_depot_nonzero_pct;
    highs.dual_depot_entropy = resultado.dual_depot_entropy;
    highs.dual_depot_top1_mass = resultado.dual_depot_top1_mass;
    highs.dual_depot_top2_mass = resultado.dual_depot_top2_mass;
    highs.dual_customer_spearman_prev = resultado.dual_customer_spearman_prev;
    highs.dual_customer_cosine_prev = resultado.dual_customer_cosine_prev;
    highs.dual_customer_top10_jaccard_prev = resultado.dual_customer_top10_jaccard_prev;
    highs.dual_customer_top20_jaccard_prev = resultado.dual_customer_top20_jaccard_prev;
    highs.dual_depot_spearman_prev = resultado.dual_depot_spearman_prev;
    highs.dual_depot_cosine_prev = resultado.dual_depot_cosine_prev;
    if (highs.solved && highs.decoded_valid) {
      highs.snapshot_feasible = true;
      auto &cache = master_session_cache();
      cache.valid = true;
      cache.ordered_keys.clear();
      cache.selected_keys.clear();
      for (const auto &col : snapshot_incremental.columnas) {
        cache.ordered_keys.push_back(col.clave_canonica);
      }
      for (std::size_t idx : highs.selected_indices) {
        if (idx < snapshot_incremental.columnas.size()) {
          cache.selected_keys.insert(snapshot_incremental.columnas[idx].clave_canonica);
        }
      }
      return highs;
    }

    InternalSolveOutcome interno = resolver_master_interno_exacto(snapshot_incremental, inst, cfg);
    if (!interno.solved) {
      highs.used_fallback = true;
      return highs;
    }
    resultado = decodificar_seleccion_master(snapshot_incremental.columnas, interno.selected_indices, mat, inst);
    resultado.backend_name = "internal-exact";
    resultado.used_fallback = true;
    resultado.snapshot_feasible = true;
    resultado.customer_duals = highs.customer_duals;
    resultado.depot_duals = highs.depot_duals;
    resultado.lp_duals_valid = highs.lp_duals_valid;
    resultado.lp_status = highs.lp_status;
    resultado.lp_optimal = highs.lp_optimal;
    resultado.master_call_reason = highs.master_call_reason;
    resultado.used_incremental_snapshot = highs.used_incremental_snapshot;
    resultado.used_warm_start = highs.used_warm_start;
    resultado.reused_columns = highs.reused_columns;
    resultado.added_columns = highs.added_columns;
    resultado.lp_solve_time_sec = highs.lp_solve_time_sec;
    resultado.mip_solve_time_sec = highs.mip_solve_time_sec;
    resultado.lp_simplex_iterations = highs.lp_simplex_iterations;
    resultado.mip_lp_iterations = highs.mip_lp_iterations;
    resultado.lp_objective = highs.lp_objective;
    resultado.num_positive_duals = highs.num_positive_duals;
    resultado.dual_customer_mean = highs.dual_customer_mean;
    resultado.dual_customer_std = highs.dual_customer_std;
    resultado.dual_customer_max = highs.dual_customer_max;
    resultado.dual_customer_min = highs.dual_customer_min;
    resultado.dual_customer_l1 = highs.dual_customer_l1;
    resultado.dual_customer_l2 = highs.dual_customer_l2;
    resultado.dual_customer_nonzero_pct = highs.dual_customer_nonzero_pct;
    resultado.dual_customer_entropy = highs.dual_customer_entropy;
    resultado.dual_customer_top10_mass = highs.dual_customer_top10_mass;
    resultado.dual_customer_top20_mass = highs.dual_customer_top20_mass;
    resultado.dual_depot_mean = highs.dual_depot_mean;
    resultado.dual_depot_std = highs.dual_depot_std;
    resultado.dual_depot_max = highs.dual_depot_max;
    resultado.dual_depot_min = highs.dual_depot_min;
    resultado.dual_depot_l1 = highs.dual_depot_l1;
    resultado.dual_depot_l2 = highs.dual_depot_l2;
    resultado.dual_depot_nonzero_pct = highs.dual_depot_nonzero_pct;
    resultado.dual_depot_entropy = highs.dual_depot_entropy;
    resultado.dual_depot_top1_mass = highs.dual_depot_top1_mass;
    resultado.dual_depot_top2_mass = highs.dual_depot_top2_mass;
    resultado.dual_customer_spearman_prev = highs.dual_customer_spearman_prev;
    resultado.dual_customer_cosine_prev = highs.dual_customer_cosine_prev;
    resultado.dual_customer_top10_jaccard_prev = highs.dual_customer_top10_jaccard_prev;
    resultado.dual_customer_top20_jaccard_prev = highs.dual_customer_top20_jaccard_prev;
    resultado.dual_depot_spearman_prev = highs.dual_depot_spearman_prev;
    resultado.dual_depot_cosine_prev = highs.dual_depot_cosine_prev;
    resultado.mensaje = highs.mensaje.empty() ? "Fallback interno activado tras fallo de HiGHS"
                                              : highs.mensaje;
    auto &cache = master_session_cache();
    cache.valid = true;
    cache.ordered_keys.clear();
    cache.selected_keys.clear();
    for (const auto &col : snapshot_incremental.columnas) {
      cache.ordered_keys.push_back(col.clave_canonica);
    }
    for (std::size_t idx : interno.selected_indices) {
      if (idx < snapshot_incremental.columnas.size()) {
        cache.selected_keys.insert(snapshot_incremental.columnas[idx].clave_canonica);
      }
    }
    return resultado;
  }

  InternalSolveOutcome interno = resolver_master_interno_exacto(snapshot_incremental, inst, cfg);
  if (!interno.solved) {
    resultado.mensaje = "No se encontro una solucion factible del master con el backend actual";
    return resultado;
  }

  resultado = decodificar_seleccion_master(snapshot_incremental.columnas, interno.selected_indices, mat, inst);
  resultado.backend_name = "internal-exact";
  resultado.used_fallback = (cfg.backend == MasterBackendKind::HighsCli && !highs_disponible);
  resultado.snapshot_feasible = true;
  auto &cache = master_session_cache();
  cache.valid = true;
  cache.ordered_keys.clear();
  cache.selected_keys.clear();
  for (const auto &col : snapshot_incremental.columnas) {
    cache.ordered_keys.push_back(col.clave_canonica);
  }
  for (std::size_t idx : interno.selected_indices) {
    if (idx < snapshot_incremental.columnas.size()) {
      cache.selected_keys.insert(snapshot_incremental.columnas[idx].clave_canonica);
    }
  }
  if (resultado.used_fallback) {
    resultado.mensaje = "HiGHS no estuvo disponible; se uso el backend interno exacto";
  }
  return resultado;
}

} // namespace alns_spl
