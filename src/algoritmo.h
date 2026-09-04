// =============================================================================
// algoritmo.h — Interfaz común para todos los algoritmos del proyecto
// =============================================================================
//
// Este archivo define el "contrato" que deben cumplir ALNS y MA|PM.
// La idea es que el código de comparación (validate.cpp, benchmark.cpp)
// pueda usar cualquier algoritmo sin saber cómo funciona por dentro.
//
// Funciona con polimorfismo: ambos algoritmos heredan de IAlgoritmo
// e implementan ejecutar(). Desde afuera solo llamas:
//
//   auto resultado = algoritmo.ejecutar(sol_inicial);
//
// y obtienes el mismo tipo de resultado sin importar qué algoritmo uses.
//
// =============================================================================
#pragma once
#include "estado.h"
#include <map>
#include <string>
#include <utility>
#include <vector>

struct EstadisticasAlgoritmo {
    std::map<std::string, double> metricas;
    std::map<std::string, std::string> etiquetas;
};

struct TraceEvent {
    int iteration = 0;
    int master_call_id = 0;
    double elapsed_sec = 0.0;
    double current_cost = 0.0;
    double best_cost = 0.0;
    std::string event_type;
    std::string operator_destroy;
    std::string operator_repair;
    bool accepted = false;
    double temperature = 0.0;
    int pool_size = 0;
    double cost_before_master = 0.0;
    double lp_objective = 0.0;
    double mip_objective = 0.0;
    double decoded_cost = 0.0;
    double cost_after_local_search = 0.0;
    double incumbent_before = 0.0;
    double incumbent_after = 0.0;
    bool reinjected = false;
    bool accepted_as_current = false;
    bool became_global_best = false;
    double delta_master_pct = 0.0;
    double delta_post_ls_pct = 0.0;
    double delta_inc_pct = 0.0;
    std::string master_type;
    std::string master_status;
    double master_runtime = 0.0;
    double master_objective = 0.0;
    double master_bound = 0.0;
    double master_gap = 0.0;
    double master_wall_time = 0.0;
    double master_time_budget = 0.0;
    int num_columns = 0;
    int num_active_columns = 0;
    int num_open_depots = 0;
    double time_master_build = 0.0;
    double time_master_incremental = 0.0;
    double time_master_model_io = 0.0;
    double time_master_parse = 0.0;
    double time_master_decode = 0.0;
    double time_validation = 0.0;
    double time_master_guidance_update = 0.0;
    double time_master_objective = 0.0;
    double time_state_copy = 0.0;
    double time_event_logging = 0.0;
    // Basic dual aggregates (per master_lp call)
    double dual_customer_mean = 0.0;
    double dual_customer_max = 0.0;
    double dual_customer_std = 0.0;
    double dual_customer_min = 0.0;
    double dual_customer_l1 = 0.0;
    double dual_customer_l2 = 0.0;
    double dual_customer_nonzero_pct = 0.0;
    double dual_customer_entropy = 0.0;
    double dual_customer_top10_mass = 0.0;
    double dual_customer_top20_mass = 0.0;
    double dual_depot_mean = 0.0;
    double dual_depot_max = 0.0;
    double dual_depot_std = 0.0;
    double dual_depot_min = 0.0;
    double dual_depot_l1 = 0.0;
    double dual_depot_l2 = 0.0;
    double dual_depot_nonzero_pct = 0.0;
    double dual_depot_entropy = 0.0;
    double dual_depot_top1_mass = 0.0;
    double dual_depot_top2_mass = 0.0;
    int num_positive_duals = 0;
    bool lp_optimal = false;
    std::string master_call_reason;
    // Stability vs previous master call
    double dual_customer_spearman_prev = 0.0;
    double dual_customer_cosine_prev = 0.0;
    double dual_customer_top10_jaccard_prev = 0.0;
    double dual_customer_top20_jaccard_prev = 0.0;
    double dual_depot_spearman_prev = 0.0;
    double dual_depot_cosine_prev = 0.0;
    double mip_incumbent = 0.0;
    double mip_bound = 0.0;
    double mip_gap = 0.0;
    std::string termination_reason;
    double temperature_before = 0.0;
    double temperature_after = 0.0;
    double best_cost_before = 0.0;
    double best_cost_after_window = 0.0;
    int evaluation_window = 0;
    int master_calls = 0;
    int reheats = 0;
    int accepted_moves = 0;
    // Per-segment operator comparison (adaptation_block events)
    int seg_dual_guided_calls = 0;
    int seg_dual_guided_improvements = 0;
    double seg_dual_guided_mean_gain = 0.0;
    int seg_conventional_calls = 0;
    int seg_conventional_improvements = 0;
    double seg_conventional_mean_gain = 0.0;
    // Per-iteration operator effect (new_incumbent / adaptation_block)
    bool dual_guided_selected = false;
    std::string destroy_operator_selected;
    std::string destroy_operator_executed;
    double objective_before_destroy = 0.0;
    double objective_after_repair = 0.0;
    double gain_after_repair_pct = 0.0;
    // Reliability-aware gate signals (A3C-S / A3D-S shadow logging)
    bool dual_gate_applicable = false;
    bool dual_gate_passed = false;
    double dual_gate_density = -1.0;
    double dual_gate_jaccard = -1.0;
    double dual_gate_cosine = -1.0;
    std::string dual_gate_failure_reason;
    bool context_gate_applicable = false;
    bool context_gate_passed = false;
    int iterations_since_best = 0;
    double seconds_since_best = 0.0;
    std::string context_gate_failure_reason;
};

struct DepotDualDetail {
    int depot_id = 0;
    double dual = 0.0;
    double slack = 0.0;
};

struct SelectedRouteDetail {
    std::string route_key;
    int depot_id = 0;
    std::vector<int> clientes;
    double route_cost = 0.0;
    double reduced_cost = 0.0;
    int observations = 0;
    int parent_state_count = 0;
    int source_initial_count = 0;
    int source_alns_count = 0;
    int source_master_count = 0;
};

struct MasterCallDetail {
    int master_call_id = 0;
    int iteration = 0;
    double elapsed_sec = 0.0;
    bool final_pass = false;
    std::string reason;
    int pool_unique_routes = 0;
    int pool_total_observations = 0;
    int pool_distinct_parent_states = 0;
    double pool_duplicate_rate = 0.0;
    int selected_route_count = 0;
    int selected_parent_state_count = 0;
    double selected_multi_parent_route_rate = 0.0;
    double selected_reused_route_rate = 0.0;
    std::vector<double> customer_duals;
    std::vector<DepotDualDetail> depot_duals;
    std::vector<SelectedRouteDetail> selected_routes;
};

// -----------------------------------------------------------------------------
// Lo que devuelve cualquier algoritmo al terminar.
// Tiene todo lo necesario para analizar qué tan bien funcionó.
// -----------------------------------------------------------------------------
struct ResultadoAlgoritmo {
    EstadoLRP mejor_estado;   // La mejor solución encontrada durante toda la corrida

    double costo_inicial;     // Z de la solución de entrada (antes de optimizar)
    double costo_final;       // Z de la mejor solución encontrada (siempre ≤ costo_inicial)
    int    iteraciones;       // Cuántas iteraciones ejecutó el algoritmo

    // Registro de cada vez que se encontró una solución mejor que la anterior.
    // Útil para graficar la curva de convergencia del algoritmo.
    // Formato: (número de iteración, costo en ese momento)
    std::vector<std::pair<int, double>> historial_mejoras;

    // Evolución de la diversidad de la población (solo MA|PM).
    // Se registra al inicio y tras cada refresco de la población.
    // Formato: (generación, BPD promedio = distancia media de pares en la población)
    std::vector<std::pair<int, double>> historial_diversidad;

    std::vector<TraceEvent> eventos;
    std::vector<MasterCallDetail> master_calls;
};

// -----------------------------------------------------------------------------
// Interfaz que todo algoritmo debe implementar.
// Si en el futuro agregas un tercer algoritmo, hereda de aquí.
// -----------------------------------------------------------------------------
class IAlgoritmo {
public:
    virtual ~IAlgoritmo() = default;

    // Ejecuta el algoritmo partiendo de sol_inicial y devuelve el resultado.
    // No modifica sol_inicial — trabaja sobre copias internas.
    virtual ResultadoAlgoritmo ejecutar(const EstadoLRP &sol_inicial) = 0;

    // Nombre del algoritmo para reportes ("ALNS", "MA|PM", etc.)
    virtual std::string nombre() const = 0;

    // Estadísticas opcionales para capas de benchmark, validación y reportes.
    // El contrato base permite exponer métricas sin obligar a que todos los
    // algoritmos compartan exactamente la misma estructura interna.
    virtual EstadisticasAlgoritmo estadisticas() const { return {}; }
};
