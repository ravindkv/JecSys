// jecPlotFit: plots from a fit.root, without refitting.
#include <iostream>

#include "CommandLine.h"
#include "FitChain.h"
#include "FitPlotter.h"
#include "Inputs.h"
#include "TextTools.h"

int main(int argc, char** argv) {
  return runMain("jecPlotFit", [&]() {
    CommandLine cli("jecPlotFit", "jecPlotFit <fit.root> [-o <dir>] [-e <epoch>]",
                    "plot a fit result written by jecFit -M FitDiagnostics");
    cli.addOption("outDir", 'o', "dir", "output directory (default: next to the fit file)");
    cli.addOption("epoch", 'e', "name",
                  "also draw the CMS-DP-2021/033 figures of this epoch (config/DpFigure.json)");
    cli.addOption("config", 0, "dir", "configuration directory (default: config)");
    cli.addOption("inputs", 0, "file", "epoch registry (default: <config>/Inputs.json)");
    cli.setFooter(
        "Writes <fit>_prefit.pdf, <fit>_postfit.pdf, <fit>_pf.pdf and <fit>_pulls.pdf; with -e also\n"
        "globalFitL3res_shifted.pdf and/or globalFitL3res_doublyshifted.pdf.");
    cli.parse(argc, argv);
    if (cli.helpRequested() || cli.positional().size() != 1) {
      std::cout << cli.help();
      return cli.helpRequested() ? 0 : 1;
    }
    const std::string fitFile = cli.positional()[0];
    FitPlotter::run(fitFile, cli.value("outDir"));
    if (cli.has("epoch")) {
      const std::string configDir = cli.value("config", "config");
      const Inputs inputs(cli.value("inputs", configDir + "/Inputs.json"));
      const std::string outDir = cli.has("outDir") ? cli.value("outDir") : textTools::dirName(fitFile);
      fitChain::dpFigures(inputs, cli.value("epoch"), fitFile, outDir, configDir);
    }
    return 0;
  });
}
