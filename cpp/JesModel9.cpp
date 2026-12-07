#include "JesModel9.h"

#include <algorithm>

#include "ConfigFile.h"
#include "JecSysError.h"

namespace {

ShapeFunction readShape(const nlohmann::json& node, const std::string& where) {
  ConfigFile::checkKeys(node, {"form", "par"}, where);
  return ShapeFunction(ConfigFile::get<std::string>(node, "form", where),
                       ConfigFile::get<std::vector<double>>(node, "par", where), where);
}

}  // namespace

JesModel9::JesModel9(const nlohmann::json& config) {
  const std::string where = "JesModel9";
  ConfigFile::checkKeys(config,
                        {"parameters", "parameterSettings", "fragWeight", "trkDataMcWeight", "responseShapes",
                         "pfShapes"},
                        where);

  static const std::vector<std::string> expected = {"p0Trk", "p1Gam", "p2HadX", "p3HadH", "p4HadE",
                                                   "p5Frag", "p6L1RC", "p7TrkD", "p8Flv"};
  std::vector<bool> active;
  parameters_ = readFitParameters(config, expected, where, active);
  for (int i = 0; i != kNPar; ++i) active_[i] = active[i];

  fragWeight_ = ConfigFile::get<double>(config, "fragWeight", where);
  trkDataMcWeight_ = ConfigFile::get<double>(config, "trkDataMcWeight", where);

  const auto shapes = ConfigFile::get<nlohmann::json>(config, "responseShapes", where);
  ConfigFile::checkKeys(shapes, {"ftd", "ftm", "fp", "fhx", "fhh", "feh", "fhw", "fl1", "f1q3"},
                        where + ": responseShapes");
  const auto shape = [&](const char* key) {
    const std::string sub = where + ": responseShapes." + key;
    if (!shapes.contains(key)) throw JecSysError(sub + " is missing");
    return readShape(shapes[key], sub);
  };
  ftd_ = shape("ftd");
  ftm_ = shape("ftm");
  fp_ = shape("fp");
  fhx_ = shape("fhx");
  fhh_ = shape("fhh");
  feh_ = shape("feh");
  fhw_ = shape("fhw");
  fl1_ = shape("fl1");
  f1q3_ = shape("f1q3");

  const auto pf = ConfigFile::get<nlohmann::json>(config, "pfShapes", where);
  for (auto it = pf.begin(); it != pf.end(); ++it) {
    const std::string sub = where + ": pfShapes." + it.key();
    if (!it.value().is_array() || it.value().size() != kNPar) {
      throw JecSysError(sub + " must have 9 entries (one per parameter, null if none)");
    }
    std::array<std::optional<ShapeFunction>, kNPar> row;
    for (int i = 0; i != kNPar; ++i) {
      if (it.value()[i].is_null()) continue;
      if (!active_[i]) throw JecSysError(sub + ": parameter " + expected[i] + " is not active but has a PF shape");
      row[i] = readShape(it.value()[i], sub + "[" + std::to_string(i) + "]");
    }
    fractionNames_.push_back(it.key());
    pfShapes_.push_back(row);
  }
}

double JesModel9::response(double pt, const double* p) const {
  // Same terms in the same order as jesFit() of globalFitL3Res.C (njesFit == 9). An
  // inactive term is left out of the sum (the macro added 0: the same value).
  const auto& on = active_;
  const double ftd = (on[0] || on[7]) ? ftd_(pt) : 0;
  double r = 1;
  if (on[0]) r += p[0] * 0.01 * ftd;                                 // tracker efficiency (data)
  if (on[1]) r += p[1] * 0.01 * fp_(pt);                             // photon scale
  if (on[2]) r += p[2] * 0.01 * fhx_(pt);                            // hadron cross-over
  if (on[3]) r += p[3] * 0.01 * fhh_(pt);                            // hadrons in HCAL
  if (on[4]) r += p[4] * 0.01 * feh_(pt);                            // hadrons in ECAL
  if (on[5]) r += fragWeight_ * p[5] * 0.01 * fhw_(pt);              // Herwig fragmentation
  if (on[6]) r += p[6] * (fl1_(pt) - 1);                             // L1RC - L1Simple
  if (on[7]) r += p[7] * 0.01 * trkDataMcWeight_ * (ftd - ftm_(pt)); // tracker data - MC
  if (on[8]) r += p[8] * (1 - f1q3_(pt));                            // Z+q vs Z+jet
  return r;
}

int JesModel9::fractionIndex(const std::string& fraction) const {
  const auto it = std::find(fractionNames_.begin(), fractionNames_.end(), fraction);
  if (it == fractionNames_.end()) {
    throw JecSysError("JesModel9 has no PF fraction '" + fraction + "'");
  }
  return static_cast<int>(it - fractionNames_.begin());
}

double JesModel9::pfFraction(int fractionIndex, double pt, const double* par) const {
  double df = 0;
  const auto& row = pfShapes_[fractionIndex];
  for (int i = 0; i != kNPar; ++i) {
    if (row[i]) df += 0.01 * (*row[i])(pt) * par[i];
  }
  return df;
}
