// =============================================================================
// alns.cpp — Loop principal del ALNS
// =============================================================================
//
// Aquí están las dos "máquinas" que hacen funcionar el ALNS:
//
//   RouletteWheel: gestiona los pesos de los operadores y los elige
//                 probabilísticamente. Aprende qué operadores funcionan bien.
//
//   SimulatedAnnealing: decide si aceptar una solución peor que la actual.
//                       Al principio acepta casi todo (temperatura alta),
//                       al final solo acepta mejoras (temperatura baja).
//
// =============================================================================
#include "alns.h"
#include <chrono>
#include <cmath>
#include <numeric>
#include <stdexcept>

namespace {

TraceEvent basic_event(int iteration, double elapsed_sec, double current_cost, double best_cost,
                       const std::string &event_type, const std::string &op_destroy,
                       const std::string &op_repair, bool accepted, double temperature,
                       int pool_size) {
  TraceEvent ev;
  ev.iteration = iteration;
  ev.elapsed_sec = elapsed_sec;
  ev.current_cost = current_cost;
  ev.best_cost = best_cost;
  ev.event_type = event_type;
  ev.operator_destroy = op_destroy;
  ev.operator_repair = op_repair;
  ev.accepted = accepted;
  ev.temperature = temperature;
  ev.pool_size = pool_size;
  return ev;
}

std::string destroyer_name(int idx) {
  switch (idx) {
  case 0: return "random_removal";
  case 1: return "worst_removal";
  case 2: return "shaw_removal";
  case 3: return "route_removal";
  case 4: return "depot_closing";
  default: return "destroy_" + std::to_string(idx);
  }
}

std::string repairer_name(int idx) {
  switch (idx) {
  case 0: return "greedy_repair";
  case 1: return "regret2_repair";
  default: return "repair_" + std::to_string(idx);
  }
}

double elapsed_since(const std::chrono::steady_clock::time_point &t0) {
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}

bool stop_by_time(const ConfigALNS &cfg, double elapsed_sec) {
  return cfg.stopping_mode == ALNSStoppingMode::WallTime && cfg.time_limit_sec > 0.0 &&
         elapsed_sec >= cfg.time_limit_sec;
}

} // namespace

// =============================================================================
// Clase RouletteWheel — Ruleta adaptativa de selección de operadores
// =============================================================================
//
// Cada operador tiene un "peso" que representa su historial de éxito relativo.
// Cuando se llama seleccionar(), se elige un operador con probabilidad
// proporcional a su peso — los más pesados salen más seguido.
//
// Al final de cada "segmento" de iteraciones, los pesos se actualizan con
// la fórmula exponencial suavizada:
//   w_i = w_i × (1 − ρ) + ρ × (score_i / usos_i)
//
// Con ρ cercano a 1 el sistema aprende rápido pero olvida rápido.
// Con ρ cercano a 0 el sistema aprende despacio pero retiene memoria.
// =============================================================================
class RouletteWheel {
public:
  // Inicializar con todos los pesos iguales (1.0) — sin preferencia inicial
  explicit RouletteWheel(int n_operadores)
      : n(n_operadores), pesos(n_operadores, 1.0),
        scores(n_operadores, 0.0), usos(n_operadores, 0) {}

  // Seleccionar un operador: genera un número aleatorio en [0, suma_de_pesos]
  // y avanza por la "rueda" sumando pesos hasta superar ese número.
  int seleccionar(std::mt19937 &rng) const {
    double total = std::accumulate(pesos.begin(), pesos.end(), 0.0);
    std::uniform_real_distribution<double> dist(0.0, total);
    double r = dist(rng), acum = 0.0;
    for (int i = 0; i < n; ++i) {
      acum += pesos[i];
      if (r <= acum) return i;
    }
    return n - 1; // fallback por precisión de punto flotante
  }

  // Anotar el puntaje obtenido por el operador i en esta iteración
  void registrar(int i, double sigma) {
    scores[i] += sigma;
    usos[i] += 1;
  }

  // Actualizar pesos al final del segmento usando la fórmula:
  //   w_i = w_i*(1-ρ) + ρ*(score_i/usos_i)
  // Luego resetear scores y usos para el próximo segmento.
  void actualizar_pesos(double rho) {
    for (int i = 0; i < n; ++i) {
      if (usos[i] > 0)
        pesos[i] = pesos[i] * (1.0 - rho) + rho * (scores[i] / usos[i]);
      scores[i] = 0.0;
      usos[i] = 0;
    }
  }

  const std::vector<double> &get_pesos() const { return pesos; }

private:
  int n;
  std::vector<double> pesos;  // pesos actuales de cada operador
  std::vector<double> scores; // suma de puntajes en el segmento actual
  std::vector<int> usos;      // cuántas veces se usó en el segmento actual
};

// =============================================================================
// Clase SimulatedAnnealing — Criterio de aceptación de soluciones peores
// =============================================================================
//
// El SA permite aceptar soluciones peores que la actual con cierta probabilidad.
// Esto evita que el algoritmo quede atrapado en un óptimo local: a veces hay
// que "subir una colina" para luego poder "bajar a un valle más profundo".
//
// La probabilidad de aceptar una solución peor es:
//   P = exp(-(costo_nuevo - costo_actual) / T)
//
// Con T alta (inicio): P ≈ 1 → acepta casi todo (exploración amplia).
// Con T baja (final):  P ≈ 0 → solo acepta mejoras (explotación local).
//
// La temperatura baja en cada iteración: T = max(T × α, T_end).
// =============================================================================
class SimulatedAnnealing {
public:
  SimulatedAnnealing(double T0, double T_end, double alpha)
      : T(T0), T_end(T_end), alpha(alpha) {
    if (alpha <= 0.0 || alpha >= 1.0)
      throw std::invalid_argument("factor_enfriamiento debe estar en (0,1)");
    if (T0 <= T_end)
      throw std::invalid_argument("temperatura_inicial debe ser > temperatura_final");
  }

  // Decidir si aceptar s_nuevo con costo costo_nuevo, viniendo de costo_actual.
  // Si s_nuevo es mejor (o igual), siempre se acepta.
  // Si es peor, se acepta con probabilidad exp(-Δ/T).
  bool aceptar(double costo_nuevo, double costo_actual, std::mt19937 &rng) {
    if (costo_nuevo <= costo_actual) return true;
    double prob = std::exp(-(costo_nuevo - costo_actual) / T);
    std::uniform_real_distribution<double> dist(0.0, 1.0);
    return dist(rng) < prob;
  }

  // Reducir la temperatura: T = max(T × α, T_end).
  // Se llama una vez por iteración.
  void enfriar() { T = std::max(T * alpha, T_end); }

  double temperatura() const { return T; }

private:
  double T;      // temperatura actual (empieza en T0 y baja)
  double T_end;  // temperatura mínima (no bajar de aquí)
  double alpha;  // factor de enfriamiento ∈ (0,1)
};

// =============================================================================
// ejecutar_alns — El loop principal
// =============================================================================
//
// Cada iteración:
//   1. Seleccionar destructor y reparador con la ruleta
//   2. s_nuevo = reparador(destructor(s.copy(), rng), rng)
//   3. Clasificar s_nuevo en uno de 4 casos:
//        σ1: es el nuevo mejor global → guardar como s_best, actualizar s
//        σ2: mejora s actual pero no el global → actualizar s
//        σ3: aceptado por SA aunque sea peor → actualizar s
//        σ4: rechazado → s no cambia
//   4. Registrar el puntaje obtenido en la ruleta
//   5. Enfriar la temperatura
//   6. Cada `segmento` iteraciones, recalcular pesos de la ruleta
//
// Nota sobre s.copy() en el destructor:
//   Se pasa una copia de s, no s mismo, para que si el resultado es peor
//   podamos volver a s sin haber modificado nada.
// =============================================================================
ResultadoAlgoritmo ejecutar_alns(const EstadoLRP &sol_inicial,
                                 const std::vector<OperadorFn> &destroyers,
                                 const std::vector<OperadorFn> &repairers,
                                 const ConfigALNS &cfg,
                                 const ALNSCallbacks *callbacks) {
  if (destroyers.empty() || repairers.empty())
    throw std::invalid_argument("Se necesita al menos 1 destroy y 1 repair");

  std::mt19937 rng(cfg.semilla);
  const auto t0 = std::chrono::steady_clock::now();

  // Una ruleta independiente para destructores y otra para reparadores
  RouletteWheel ruleta_d((int)destroyers.size());
  RouletteWheel ruleta_r((int)repairers.size());
  SimulatedAnnealing sa(cfg.temperatura_inicial, cfg.temperatura_final,
                        cfg.factor_enfriamiento);

  // s = solución actual (la que guía la búsqueda)
  // s_best = mejor solución vista en toda la corrida (lo que devolvemos al final)
  EstadoLRP s = sol_inicial.copy();
  EstadoLRP s_best = s.copy();
  double f_s = s.objective();
  double f_best = f_s;

  // Inicializar el resultado con el estado inicial
  ResultadoAlgoritmo resultado{s_best, f_s, f_best, 0, {}, {}, {}, {}};
  resultado.historial_mejoras.push_back({0, f_best}); // punto de partida
  resultado.eventos.push_back(
      basic_event(0, 0.0, f_s, f_best, "checkpoint", "", "", true, sa.temperatura(), 0));

  if (callbacks != nullptr && callbacks->on_initial_state) {
    callbacks->on_initial_state(s_best, 0);
  }

  int accepted_moves = 0;
  int iter_sin_mejora = 0;
  std::size_t next_checkpoint = 0;
  for (int iter = 1; iter <= cfg.max_iteraciones; ++iter) {
    const double elapsed_before_iter = elapsed_since(t0);
    if (stop_by_time(cfg, elapsed_before_iter)) {
      resultado.iteraciones = iter - 1;
      break;
    }
    if (cfg.max_iter_sin_mejora > 0 && iter_sin_mejora >= cfg.max_iter_sin_mejora) {
      resultado.iteraciones = iter - 1;
      break;
    }
    // ── Paso 1: elegir operadores ────────────────────────────────────────────
    int id_d = ruleta_d.seleccionar(rng);
    int id_r = ruleta_r.seleccionar(rng);
    const std::string op_destroy = destroyer_name(id_d);
    const std::string op_repair = repairer_name(id_r);

    // ── Paso 2: destruir y reparar ───────────────────────────────────────────
    // s.copy() porque los operadores trabajan por valor sobre una copia.
    // std::move en el paso de reparación para evitar una copia extra.
    const auto destroy_start = std::chrono::steady_clock::now();
    EstadoLRP s_nuevo = destroyers[id_d](s.copy(), rng);
    if (callbacks != nullptr && callbacks->on_destroy_time) {
      callbacks->on_destroy_time(
          std::chrono::duration<double>(std::chrono::steady_clock::now() - destroy_start).count());
    }
    const auto repair_start = std::chrono::steady_clock::now();
    s_nuevo = repairers[id_r](std::move(s_nuevo), rng);
    if (callbacks != nullptr && callbacks->on_repair_time) {
      callbacks->on_repair_time(
          std::chrono::duration<double>(std::chrono::steady_clock::now() - repair_start).count());
    }
    double f_nuevo = s_nuevo.objective();

    // ── Paso 3: clasificar el resultado y actualizar s/s_best ────────────────
    double sigma = cfg.sigma4; // por defecto: rechazado
    bool accepted = false;

    if (f_nuevo < f_best) {
      // Caso σ1: nuevo mejor global
      s_best = s_nuevo.copy();
      f_best = f_nuevo;
      s = std::move(s_nuevo);
      f_s = f_best;
      sigma = cfg.sigma1;
      accepted = true;
      accepted_moves += 1;
      resultado.historial_mejoras.push_back({iter, f_best});
      resultado.eventos.push_back(basic_event(iter, elapsed_since(t0), f_s, f_best,
                                              "new_incumbent", op_destroy, op_repair, true,
                                              sa.temperatura(), 0));
      if (callbacks != nullptr && callbacks->on_new_global_best) {
        callbacks->on_new_global_best(s_best, iter);
      }
      if (callbacks != nullptr && callbacks->on_state_accepted) {
        callbacks->on_state_accepted(s, iter);
      }
    } else if (f_nuevo < f_s) {
      // Caso σ2: mejora la solución actual pero no el global
      s = std::move(s_nuevo);
      f_s = f_nuevo;
      sigma = cfg.sigma2;
      accepted = true;
      accepted_moves += 1;
      if (callbacks != nullptr && callbacks->on_state_accepted) {
        callbacks->on_state_accepted(s, iter);
      }
    } else {
      const auto acceptance_start = std::chrono::steady_clock::now();
      const bool accepted_sa = sa.aceptar(f_nuevo, f_s, rng);
      if (callbacks != nullptr && callbacks->on_acceptance_time) {
        callbacks->on_acceptance_time(
            std::chrono::duration<double>(std::chrono::steady_clock::now() - acceptance_start).count());
      }
      if (accepted_sa) {
      // Caso σ3: aceptado por SA aunque sea peor (movimiento de exploración)
        s = std::move(s_nuevo);
        f_s = f_nuevo;
        sigma = cfg.sigma3;
        accepted = true;
        accepted_moves += 1;
        if (callbacks != nullptr && callbacks->on_state_accepted) {
          callbacks->on_state_accepted(s, iter);
        }
      }
    }
    // Caso σ4: rechazado — s no cambia (sigma ya vale cfg.sigma4)

    // ── Paso 4: aprender de este resultado ───────────────────────────────────
    ruleta_d.registrar(id_d, sigma);
    ruleta_r.registrar(id_r, sigma);

    // ── Paso 5: enfriar temperatura ──────────────────────────────────────────
    sa.enfriar();

    iter_sin_mejora = (sigma == cfg.sigma1) ? 0 : iter_sin_mejora + 1;

    // ── Paso 6: actualizar pesos de la ruleta cada `segmento` iteraciones ────
    if (iter % cfg.segmento == 0) {
      ruleta_d.actualizar_pesos(cfg.factor_reaccion);
      ruleta_r.actualizar_pesos(cfg.factor_reaccion);
      resultado.eventos.push_back(basic_event(iter, elapsed_since(t0), f_s, f_best,
                                              "adaptation_block", op_destroy, op_repair,
                                              accepted, sa.temperatura(), 0));
    }

    while (next_checkpoint < cfg.checkpoint_seconds.size() &&
           elapsed_since(t0) >= cfg.checkpoint_seconds[next_checkpoint]) {
      TraceEvent checkpoint = basic_event(iter, elapsed_since(t0), f_s, f_best, "checkpoint", "", "",
                                          accepted, sa.temperatura(), 0);
      checkpoint.accepted_moves = accepted_moves;
      resultado.eventos.push_back(checkpoint);
      ++next_checkpoint;
    }

    resultado.iteraciones = iter;
  }

  // Empaquetar el resultado final
  resultado.mejor_estado = std::move(s_best);
  resultado.costo_final = f_best;
  if (resultado.iteraciones == 0) {
    resultado.iteraciones = cfg.max_iteraciones;
  }
  return resultado;
}
