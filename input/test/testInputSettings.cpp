// Unit tests of the settings of the input creation: every input/config/*.json resolves
// for every epoch of config/Inputs.json and parses into the classes' typed settings, and
// bad settings are reported with a clear message. Run from the repository root.
#include <filesystem>

#include "ConfigFile.h"
#include "InputChain.h"
#include "Inputs.h"
#include "Reprocess.h"
#include "TAttMarker.h"
#include "TdrStyle.h"
#include "TestTools.h"

namespace {

using testTools::throwsError;

void testAllConfigs() {
  const Inputs inputs("config/Inputs.json");
  int files = 0;
  for (const auto& entry : std::filesystem::directory_iterator("input/config")) {
    if (entry.path().extension() != ".json") continue;
    ++files;
    const ConfigFile config(entry.path().string());
    for (const std::string& name : inputs.epochNames()) {
      const Epoch& epoch = inputs.epoch(name);
      try {
        config.resolve(epoch.era, epoch.name);
      } catch (const JecSysError& error) {
        std::cout << "  " << error.what() << "\n";
        CHECK(false);
      }
    }
  }
  CHECK(files == 6);

  // Every step parses its settings in its constructor (with TdrStyle.json).
  for (const std::string& name : inputs.epochNames()) {
    try {
      const InputChain chain(inputs, inputs.epoch(name), InputChain::Options());
    } catch (const JecSysError& error) {
      std::cout << "  " << name << ": " << error.what() << "\n";
      CHECK(false);
    }
  }
}

void testChain() {
  const Inputs inputs("config/Inputs.json");
  const Epoch& epoch = inputs.epoch("2016GH");
  InputChain::Options options;
  options.steps = {"softrad3"};
  CHECK(throwsError([&] { InputChain(inputs, epoch, options); }, "unknown step 'softrad3'"));
  options.steps = {"reprocess"};
  options.jecInversion = "bisect";
  CHECK(throwsError([&] { InputChain(inputs, epoch, options); }, "must be getx, memo or secant"));
}

void testReprocessSettings() {
  const Inputs inputs("config/Inputs.json");
  for (const std::string& name : inputs.epochNames()) {
    const Reprocess reprocess(inputs, inputs.epoch(name));
    const ReprocessSettings& s = reprocess.settings();
    CHECK(s.inversion == "memo");
    CHECK(s.inputs.at("multijet").rfind("../jecsysdp2021033/", 0) == 0);  // {dp} resolved
    CHECK(!s.correctors.empty() && !s.combined.empty());
  }
  const ReprocessSettings parsed = ReprocessSettings::parse(
      ConfigFile("input/config/Reprocess.json").resolve("UL18", "2018ABCD"), "test", inputs);
  CHECK(parsed.marker.at("hadw").at("mpfchs1") == kFullCircle && parsed.color.at("incjet") == kOrange + 2);
  CHECK(parsed.inputs.count("zllDirectory") == 0 && parsed.zllDirectory == "Run2018ABCD");
  CHECK(inputTools::rootConstant("kGreen+2", "test") == kGreen + 2);
  CHECK(TdrStyle::rootConstant("kGray+2", "test") == kGray + 2);
  CHECK(throwsError([] { inputTools::rootConstant("kPurple", "test"); }, "unknown ROOT constant 'kPurple'"));
}

void testTdrStyle() {
  const auto style = [](const char* setters) {
    return TdrStyle(nlohmann::json::parse(std::string(R"({"name": "s", "title": "t", "setters": )") + setters + "}"),
                    "test");
  };
  style(R"([["SetOptStat", 0], ["SetTitleSize", 0.06, "XYZ"], ["SetTitleFont", 42], ["SetPaperSize", 20.0, 20]])");
  CHECK(throwsError([&] { style(R"([["SetNoSuchThing", 1]])"); }, "unknown TStyle setter"));
  CHECK(throwsError([&] { style(R"([["SetOptStat", 0.5]])"); }, "has the wrong type"));
  CHECK(throwsError([&] { style(R"([["SetFitFormat", 5]])"); }, "has the wrong type"));
  CHECK(throwsError([&] { style(R"([["SetPaperSize", 20.0]])"); }, "expects 2 argument(s)"));
  CHECK(throwsError([&] { style(R"([["SetTitleSize", 0.06, "XYZ", 1]])"); }, "expects 1 or 2 arguments"));
}

}  // namespace

int main() {
  testAllConfigs();
  testChain();
  testReprocessSettings();
  testTdrStyle();
  return testTools::finish("testInputSettings");
}
