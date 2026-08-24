#include "shared.h"

#include "json_utils.h"

#include <chrono>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace experiments {

namespace {

std::string timestamp_for_run() {
  const auto now = std::chrono::system_clock::now();
  const std::time_t t = std::chrono::system_clock::to_time_t(now);
  std::tm tm = *std::localtime(&t);
  std::ostringstream ss;
  ss << std::put_time(&tm, "%Y%m%d-%H%M%S");
  return ss.str();
}

} // namespace

std::string sanitize_token(const std::string &value) {
  std::string out;
  out.reserve(value.size());
  for (char c : value) {
    const bool alnum = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                       (c >= '0' && c <= '9');
    if (alnum) {
      out.push_back(c);
    } else if (c == '-' || c == '_' || c == '.') {
      out.push_back(c);
    } else {
      out.push_back('_');
    }
  }
  if (out.empty()) {
    return "run";
  }
  return out;
}

RunArtifacts crear_run_artifacts(const std::string &workflow, const std::string &mode) {
  RunArtifacts out;
  out.workflow = workflow;
  out.mode = mode;
  out.run_id = timestamp_for_run() + "_" + sanitize_token(workflow) + "_" + sanitize_token(mode);
  out.root_dir = fs::path("results") / out.run_id;
  out.logs_dir = out.root_dir / "logs";
  out.runs_dir = out.root_dir / "runs";
  out.plots_dir = out.root_dir / "plots";
  out.metadata_json_path = out.root_dir / "metadata.json";
  out.summary_csv_path = out.root_dir / "summary.csv";
  out.events_csv_path = out.root_dir / "events.csv";
  fs::create_directories(out.logs_dir);
  fs::create_directories(out.runs_dir);
  fs::create_directories(out.plots_dir);
  return out;
}

void escribir_metadata_run(const RunArtifacts &artifacts,
                           const std::vector<std::string> &cli_args,
                           const std::vector<std::string> &inputs,
                           const std::vector<ExperimentRecipe> &recipes,
                           const std::vector<std::string> &legacy_outputs) {
  std::ofstream out(artifacts.metadata_json_path);
  out << "{\n";
  out << "  \"run_id\": " << json_str(artifacts.run_id) << ",\n";
  out << "  \"workflow\": " << json_str(artifacts.workflow) << ",\n";
  out << "  \"mode\": " << json_str(artifacts.mode) << ",\n";
  out << "  \"summary_csv\": " << json_str(artifacts.summary_csv_path.filename().string()) << ",\n";
  out << "  \"events_csv\": " << json_str(artifacts.events_csv_path.filename().string()) << ",\n";
  out << "  \"cli_args\": [";
  for (std::size_t i = 0; i < cli_args.size(); ++i) {
    if (i > 0) {
      out << ", ";
    }
    out << json_str(cli_args[i]);
  }
  out << "],\n";
  out << "  \"inputs\": [";
  for (std::size_t i = 0; i < inputs.size(); ++i) {
    if (i > 0) {
      out << ", ";
    }
    out << json_str(inputs[i]);
  }
  out << "],\n";
  out << "  \"legacy_outputs\": [";
  for (std::size_t i = 0; i < legacy_outputs.size(); ++i) {
    if (i > 0) {
      out << ", ";
    }
    out << json_str(legacy_outputs[i]);
  }
  out << "],\n";
  out << "  \"recipes\": [";
  for (std::size_t i = 0; i < recipes.size(); ++i) {
    if (i > 0) {
      out << ',';
    }
    out << "\n    {\"modo\": " << json_str(recipes[i].modo)
        << ", \"etiqueta\": " << json_str(recipes[i].etiqueta)
        << ", \"familia\": " << json_str(recipes[i].familia)
        << ", \"settings\": " << json_str(recipes[i].settings)
        << ", \"seed\": " << recipes[i].seed
        << ", \"replication\": " << recipes[i].replication << "}";
  }
  if (!recipes.empty()) {
    out << '\n';
  }
  out << "  ]\n";
  out << "}\n";
}

} // namespace experiments
