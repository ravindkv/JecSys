#include "JesModel2.h"

#include "ConfigFile.h"
#include "JecSysError.h"

JesModel2::JesModel2(const nlohmann::json& config) {
  const std::string where = "JesModel2";
  ConfigFile::checkKeys(config, {"parameters", "parameterSettings", "ptRef", "offsetWeight", "responseShapes"}, where);

  std::vector<bool> active;
  parameters_ = readFitParameters(config, {"p0Abs", "p1Spr"}, where, active);
  for (int i = 0; i != kNPar; ++i) {
    if (!active[i]) throw JecSysError(where + ": every parameter of JesModel2 must be active");
  }
  ptRef_ = ConfigFile::get<double>(config, "ptRef", where);
  offsetWeight_ = ConfigFile::get<double>(config, "offsetWeight", where);

  const auto shapes = ConfigFile::get<nlohmann::json>(config, "responseShapes", where);
  ConfigFile::checkKeys(shapes, {"fhb", "fl1"}, where + ": responseShapes");
  const auto shape = [&](const char* key) {
    const std::string sub = where + ": responseShapes." + key;
    const auto node = ConfigFile::get<nlohmann::json>(shapes, key, where + ": responseShapes");
    ConfigFile::checkKeys(node, {"form", "par"}, sub);
    return ShapeFunction(ConfigFile::get<std::string>(node, "form", sub),
                         ConfigFile::get<std::vector<double>>(node, "par", sub), sub);
  };
  fhb_ = shape("fhb");
  fl1_ = shape("fl1");
}

double JesModel2::response(double pt, const double* p) const {
  // Same operations in the same order as jesFit() of the UL17 globalFitL3Res.C.
  return (p[0] + p[1] / 3. * 100 * (fhb_(pt) - fhb_(ptRef_)) + offsetWeight_ * (fl1_(pt) - fl1_(ptRef_)));
}

int JesModel2::fractionIndex(const std::string& fraction) const {
  throw JecSysError("JesModel2 predicts no PF fractions (asked for '" + fraction +
                    "'); remove the PF channels from the card (config/MakeCard.json: pfFractions)");
}

double JesModel2::pfFraction(int, double, const double*) const { return 0; }
