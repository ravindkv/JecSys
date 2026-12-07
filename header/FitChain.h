#pragma once
// The stages of the fit half of the package as functions, so that the executables
// (jecMakeCard, jecWorkspace, jecFit, jecPlotFit) and the driver (runFit) share one
// implementation: card -> workspace -> fit -> DP figures.
#include <string>
#include <vector>

#include "Datacard.h"
#include "FitMethod.h"
#include "Inputs.h"

namespace fitChain {

// forfit file -> input/forfit/card/<corLevel>/<epoch>/{datacard.txt, shapes.root}
Datacard makeCard(const Inputs& inputs, const std::string& epochName, const std::string& configDir);

// datacard -> workspace. The model is `modelName`, or if that is empty the physicsModel
// of the card's epoch (JesModel9 for a combined card). Its configuration is
// config/<model>.json with the era and epoch overrides of the card's epoch (defaults
// only for a combined card).
void makeWorkspace(const Inputs& inputs, const std::string& cardPath, const std::string& workspacePath,
                   const std::string& modelName, const std::string& configDir);

// workspace -> results of one method
void fit(const std::string& workspacePath, const FitOptions& options);

// fit.root (-M FitDiagnostics) -> the CMS-DP-2021/033 figures of the epoch in `outDir`
// (config/DpFigure.json). Returns the paths written.
std::vector<std::string> dpFigures(const Inputs& inputs, const std::string& epochName, const std::string& fitFile,
                                   const std::string& outDir, const std::string& configDir);

}  // namespace fitChain
