#pragma once
// The 2-parameter JES model of the DP-2021-033 UL17 global fit (was jesFit with
// njesFit == 2 in the UL17 globalFitL3Res.C):
//   response(pt) = p0 + p1/3*100*(fhb(pt) - fhb(ptRef)) + offsetWeight*(fl1(pt) - fl1(ptRef))
// p0 is the absolute scale at ptRef, p1 the change of the single-pion response (Run I
// shape fhb), and the offset term has a fixed size (was fixOff). It predicts no PF
// fractions. All numbers are in config/JesModel2.json.
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "PhysicsModel.h"
#include "ShapeFunction.h"

class JesModel2 : public PhysicsModel {
 public:
  static constexpr int kNPar = 2;
  explicit JesModel2(const nlohmann::json& config);

  std::string name() const override { return "JesModel2"; }
  const std::vector<FitParameter>& parameters() const override { return parameters_; }
  double response(double pt, const double* par) const override;
  int fractionIndex(const std::string& fraction) const override;
  double pfFraction(int fractionIndex, double pt, const double* par) const override;

 private:
  std::vector<FitParameter> parameters_;
  double ptRef_ = 0;
  double offsetWeight_ = 0;
  ShapeFunction fhb_, fl1_;
};
