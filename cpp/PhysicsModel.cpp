#include "PhysicsModel.h"

#include <nlohmann/json.hpp>

#include "ConfigFile.h"
#include "JecSysError.h"
#include "JesModel2.h"
#include "JesModel9.h"
#include "TextTools.h"

std::vector<FitParameter> readFitParameters(const nlohmann::json& config, const std::vector<std::string>& expected,
                                            const std::string& where, std::vector<bool>& active) {
  const auto names = ConfigFile::get<std::vector<std::string>>(config, "parameters", where);
  if (names != expected) {
    throw JecSysError(where + ": 'parameters' must be [" + textTools::join(expected, ", ") +
                      "] (the order is part of the model)");
  }
  const auto settings = ConfigFile::get<nlohmann::json>(config, "parameterSettings", where);
  ConfigFile::checkKeys(settings, {expected.begin(), expected.end()}, where + ": parameterSettings");
  std::vector<FitParameter> parameters;
  active.clear();
  for (const std::string& name : expected) {
    const std::string sub = where + ": parameterSettings." + name;
    const auto node = ConfigFile::get<nlohmann::json>(settings, name, where + ": parameterSettings");
    ConfigFile::checkKeys(node, {"start", "step", "range", "penalized", "active"}, sub);
    FitParameter p;
    p.name = name;
    p.start = ConfigFile::get<double>(node, "start", sub);
    p.step = ConfigFile::get<double>(node, "step", sub);
    const auto range = ConfigFile::get<std::vector<double>>(node, "range", sub);
    if (range.size() != 2) throw JecSysError(sub + ": range must be [min, max]");
    p.lower = range[0];
    p.upper = range[1];
    p.penalized = ConfigFile::get<bool>(node, "penalized", sub);
    active.push_back(ConfigFile::get<bool>(node, "active", sub));
    parameters.push_back(p);
  }
  return parameters;
}

// Model registry: the names "jecWorkspace -P <name>" and "physicsModel" in
// config/Inputs.json accept. The configuration is config/<name>.json.
std::vector<std::string> physicsModelNames() { return {"JesModel9", "JesModel2"}; }

std::unique_ptr<PhysicsModel> makePhysicsModel(const std::string& name, const std::string& configText) {
  nlohmann::json config;
  try {
    config = nlohmann::json::parse(configText);
  } catch (const nlohmann::json::exception& error) {
    throw JecSysError("Cannot parse the configuration of model " + name + ": " + error.what());
  }
  if (name == "JesModel9") return std::make_unique<JesModel9>(config);
  if (name == "JesModel2") return std::make_unique<JesModel2>(config);
  throw JecSysError("Unknown physics model '" + name + "' (known: " + textTools::join(physicsModelNames(), ", ") +
                    ")");
}
