#pragma once

#include "../algoritmo.h"
#include "../alns/operadores.h"
#include "../alns/solver.h"
#include "../alns_spl/solver.h"
#include "../export_json.h"
#include "../mapm/mapm.h"
#include "../validador.h"

#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace experiments {

namespace fs = std::filesystem;

struct ExperimentRecipe {
  std::string modo;
  std::string etiqueta;
  std::string familia;
  std::function<std::unique_ptr<IAlgoritmo>(int, int, int, double)> crear;
  std::string settings;
  int seed = 42;
  int replication = 1;
  double time_limit_sec_override = 0.0;
};

struct RunArtifacts {
  std::string workflow;
  std::string mode;
  std::string run_id;
  fs::path root_dir;
  fs::path logs_dir;
  fs::path runs_dir;
  fs::path plots_dir;
  fs::path metadata_json_path;
  fs::path summary_csv_path;
  fs::path events_csv_path;
};

struct ExperimentRecord {
  std::string workflow;
  std::string mode;
  std::string run_id;
  int seed = 42;
  int replication = 1;
  std::string algoritmo;
  std::string familia;
  std::string nombre;
  std::string settings;
  int num_clientes = 0;
  int num_depositos = 0;
  double costo_inicial = 0.0;
  double costo_final = 0.0;
  double cd = 0.0;
  double cr = 0.0;
  double bks = -1.0;
  double gap_bks = -1.0;
  double tiempo_seg = 0.0;
  int nb_dep = 0;
  int nb_veh = 0;
  bool factible = false;
  bool val_ok = false;
  bool val_r1 = false;
  bool val_r3 = false;
  bool val_r4 = false;
  bool val_r5 = false;
  bool val_r6 = false;
  std::map<std::string, double> metricas;
  std::map<std::string, std::string> etiquetas;
  std::vector<std::pair<int, double>> historial_mejoras;
  std::vector<std::pair<int, double>> historial_diversidad;
  std::vector<TraceEvent> eventos;
  std::vector<MasterCallDetail> master_calls;
  std::vector<std::pair<double, double>> trace_anytime; // (elapsed_sec, best_cost) solo mejoras
  std::string detail_json_relpath;
  std::string solution_json_relpath;
  std::string highs_log_relpath;
};

std::map<std::string, double> leer_bks(const std::string &ruta_csv);
void descomponer_costo(const EstadoLRP &e, double &cd, double &cr);
ConfigALNS config_alns_base();
std::vector<OperadorFn> destroyers_base();
std::vector<OperadorFn> repairers_base();
alns_spl::ConfigALNSSPL config_spl_base(alns_spl::VarianteALNSSPL variante);
std::vector<ExperimentRecipe> recipes_benchmark();
std::vector<ExperimentRecipe> seleccionar_recipes(const std::string &modo);
std::vector<int> benchmark_seeds();

struct BenchmarkProfile {
  std::string name;
  double time_limit_sec = 30.0;
  std::vector<int> seeds = {11, 23, 37};
};
BenchmarkProfile benchmark_profile_por_defecto();
BenchmarkProfile leer_benchmark_profile(const fs::path &path);

std::string sanitize_token(const std::string &value);
RunArtifacts crear_run_artifacts(const std::string &workflow, const std::string &mode);
void escribir_metadata_run(const RunArtifacts &artifacts,
                           const std::vector<std::string> &cli_args,
                           const std::vector<std::string> &inputs,
                           const std::vector<ExperimentRecipe> &recipes,
                           const std::vector<std::string> &legacy_outputs = {});
ExperimentRecord ejecutar_receta_en_instancia(const std::string &ruta_dat,
                                              const std::map<std::string, double> &bks_map,
                                              const ExperimentRecipe &recipe,
                                              const RunArtifacts &artifacts);
void exportar_registros_csv(const std::vector<ExperimentRecord> &registros,
                            const std::string &ruta);
void exportar_eventos_csv(const std::vector<ExperimentRecord> &registros,
                          const std::string &ruta);

// Escritura incremental (streaming): escribir cabecera una vez, luego una fila por record
void escribir_cabecera_registros_csv(std::ostream &f);
void escribir_registro_csv(std::ostream &f, const ExperimentRecord &r);
void escribir_cabecera_eventos_csv(std::ostream &f);
void escribir_eventos_record_csv(std::ostream &f, const ExperimentRecord &r);
std::string etiqueta_val(const ExperimentRecord &r);
double metric_or(const ExperimentRecord &r, const std::string &key, double fallback = 0.0);
std::string label_or(const ExperimentRecord &r, const std::string &key,
                     const std::string &fallback = "n/a");

} // namespace experiments
