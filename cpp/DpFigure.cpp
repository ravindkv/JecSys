#include "DpFigure.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <type_traits>
#include <iostream>
#include <memory>

#include "Channel.h"
#include "Chi2Function.h"
#include "ConfigFile.h"
#include "InputFile.h"
#include "JecSysError.h"
#include "PhysicsModel.h"
#include "TCanvas.h"
#include "TF1.h"
#include "TGraphErrors.h"
#include "TH1D.h"
#include "TLatex.h"
#include "TLegend.h"
#include "TLine.h"
#include "TMatrixD.h"
#include "TROOT.h"
#include "TStyle.h"
#include "TVectorD.h"
#include "TdrStyle.h"
#include "TextTools.h"
#include "Workspace.h"

namespace {

using Json = nlohmann::json;

std::pair<double, double> readRange(const Json& node, const std::string& key, const std::string& where) {
  const auto values = ConfigFile::get<std::vector<double>>(node, key, where);
  if (values.size() != 2 || !(values[0] < values[1])) {
    throw JecSysError(where + ": '" + key + "' must be [low, high] with low < high");
  }
  return {values[0], values[1]};
}

}  // namespace

DpFigureConfig DpFigureConfig::fromJson(const Json& s, const std::string& where) {
  ConfigFile::checkKeys(s,
                        {"figures", "tdrStyle", "cmsText", "extraText", "energyText", "lumiText", "frame",
                         "selectionText", "ptBalanceHeader", "mpfHeader", "sampleLabels", "sampleStyles", "bands",
                         "inclusiveJets", "ptBalanceShift", "maxUncertainty", "multijetDown", "unityLine"},
                        where);
  DpFigureConfig c;
  c.figures = ConfigFile::get<std::vector<std::string>>(s, "figures", where);
  for (const std::string& figure : c.figures) {
    if (figure != "shifted" && figure != "doublyShifted") {
      throw JecSysError(where + ": unknown figure '" + figure + "' (known: shifted, doublyShifted)");
    }
  }
  c.tdrStyle = ConfigFile::get<std::string>(s, "tdrStyle", where);
  c.cmsText = ConfigFile::get<std::string>(s, "cmsText", where);
  c.extraText = ConfigFile::get<std::string>(s, "extraText", where);
  c.energyText = ConfigFile::get<std::string>(s, "energyText", where);
  if (!s.contains("lumiText") || s["lumiText"].is_null()) {
    throw JecSysError(where + ": 'lumiText' is not set for this epoch (set it under \"epochs\")");
  }
  c.lumiText = ConfigFile::get<std::string>(s, "lumiText", where);

  const std::string frameWhere = where + ": frame";
  const auto frame = ConfigFile::get<Json>(s, "frame", where);
  ConfigFile::checkKeys(frame, {"xTitle", "yTitle", "ptRange", "yRange", "doublyShiftedYRange"}, frameWhere);
  c.xTitle = ConfigFile::get<std::string>(frame, "xTitle", frameWhere);
  c.yTitle = ConfigFile::get<std::string>(frame, "yTitle", frameWhere);
  c.ptRange = readRange(frame, "ptRange", frameWhere);
  c.yRange = readRange(frame, "yRange", frameWhere);
  c.doublyShiftedYRange = readRange(frame, "doublyShiftedYRange", frameWhere);

  c.selectionText = ConfigFile::get<std::string>(s, "selectionText", where);
  c.ptBalanceHeader = ConfigFile::get<std::string>(s, "ptBalanceHeader", where);
  c.mpfHeader = ConfigFile::get<std::string>(s, "mpfHeader", where);
  c.sampleLabels = ConfigFile::get<std::map<std::string, std::string>>(s, "sampleLabels", where);

  const auto styles = ConfigFile::get<Json>(s, "sampleStyles", where);
  for (auto it = styles.begin(); it != styles.end(); ++it) {
    const std::string sub = where + ": sampleStyles." + it.key();
    ConfigFile::checkKeys(it.value(), {"markerSize", "lineWidth", "color"}, sub);
    DpSampleStyle style;
    if (it.value().contains("markerSize")) style.markerSize = ConfigFile::get<double>(it.value(), "markerSize", sub);
    if (it.value().contains("lineWidth")) style.lineWidth = ConfigFile::get<int>(it.value(), "lineWidth", sub);
    if (it.value().contains("color")) {
      style.color = TdrStyle::rootConstant(ConfigFile::get<std::string>(it.value(), "color", sub), sub);
    }
    c.sampleStyles[it.key()] = style;
  }

  const std::string bandsWhere = where + ": bands";
  const auto bands = ConfigFile::get<Json>(s, "bands", where);
  ConfigFile::checkKeys(bands, {"jes", "systematic", "systematicLabel", "systematicFillColor", "newJes"}, bandsWhere);
  c.jesBand = ConfigFile::get<std::string>(bands, "jes", bandsWhere);
  c.systematicBand = ConfigFile::get<std::string>(bands, "systematic", bandsWhere);
  c.systematicLabel = ConfigFile::get<std::string>(bands, "systematicLabel", bandsWhere);
  c.systematicFillColor =
      TdrStyle::rootConstant(ConfigFile::get<std::string>(bands, "systematicFillColor", bandsWhere), bandsWhere);
  c.newJesBand = ConfigFile::get<std::string>(bands, "newJes", bandsWhere);

  const std::string incWhere = where + ": inclusiveJets";
  const auto inc = ConfigFile::get<Json>(s, "inclusiveJets", where);
  ConfigFile::checkKeys(inc, {"enabled", "graph", "label", "inShifted", "inDoublyShifted", "jesOfRefIov", "jesOfRefIovFit"},
                        incWhere);
  c.incJetEnabled = ConfigFile::get<bool>(inc, "enabled", incWhere);
  c.incJetGraph = ConfigFile::get<std::string>(inc, "graph", incWhere);
  c.incJetLabel = ConfigFile::get<std::string>(inc, "label", incWhere);
  c.incJetInShifted = ConfigFile::get<bool>(inc, "inShifted", incWhere);
  c.incJetInDoublyShifted = ConfigFile::get<bool>(inc, "inDoublyShifted", incWhere);
  c.incJetJesOfRefIov = ConfigFile::get<std::string>(inc, "jesOfRefIov", incWhere);
  c.incJetJesOfRefIovFit = ConfigFile::get<std::string>(inc, "jesOfRefIovFit", incWhere);
  if (!c.incJetEnabled && (c.incJetInShifted || c.incJetInDoublyShifted)) {
    throw JecSysError(incWhere + ": inShifted / inDoublyShifted need enabled = true");
  }

  c.ptBalanceShift = ConfigFile::get<double>(s, "ptBalanceShift", where);
  c.maxUncertainty = ConfigFile::get<double>(s, "maxUncertainty", where);

  const std::string downWhere = where + ": multijetDown";
  const auto down = ConfigFile::get<Json>(s, "multijetDown", where);
  ConfigFile::checkKeys(down, {"ptMax", "markers", "color", "markerSize"}, downWhere);
  c.multijetDownPtMax = ConfigFile::get<double>(down, "ptMax", downWhere);
  for (const auto& [method, marker] : ConfigFile::get<std::map<std::string, std::string>>(down, "markers", downWhere)) {
    c.multijetDownMarkers[method] = TdrStyle::rootConstant(marker, downWhere + ".markers");
  }
  c.multijetDownColor = TdrStyle::rootConstant(ConfigFile::get<std::string>(down, "color", downWhere), downWhere);
  c.multijetDownMarkerSize = ConfigFile::get<double>(down, "markerSize", downWhere);

  c.unityLine = ConfigFile::get<bool>(s, "unityLine", where);
  return c;
}

DpFigure::DpFigure(DpFigureConfig config, const Inputs& inputs) : config_(std::move(config)), inputs_(inputs) {}

namespace {

// Every object a canvas shows must outlive it: they are kept here, and the canvases are
// deleted first.
class Keeper {
 public:
  template <class T>
  T* operator()(std::unique_ptr<T> object) {
    T* raw = object.get();
    objects_.emplace_back(std::move(object));
    return raw;
  }
  template <class T>
  T* operator()(T* object) {
    return (*this)(std::unique_ptr<T>(object));
  }

 private:
  std::vector<std::unique_ptr<TObject>> objects_;
};

template <class T>
std::unique_ptr<T> cloneOf(const T& object, const std::string& name) {
  std::unique_ptr<T> copy(static_cast<T*>(object.Clone(name.c_str())));
  if constexpr (std::is_base_of_v<TH1, T>) copy->SetDirectory(nullptr);
  return copy;
}

// A graph of the post-fit figure, as the macro had it after its first canvas (c0).
struct Series {
  std::string method, sample;
  TGraphErrors* original = nullptr;  // pre-fit graph: legend entries (style of the pre-fit file)
  TGraphErrors* shifted = nullptr;   // post-fit points (was gs2)
  TGraphErrors* down = nullptr;      // multijet: response at the recoil pT (was gfs2)
};

double interpolate(const TH1D* h, double x) { return h ? h->Interpolate(x) : 1.; }

}  // namespace

std::vector<std::string> DpFigure::run(const Epoch& epoch, const std::string& fitFile, const std::string& outDir) const {
  gROOT->SetBatch(true);
  const std::string where = "DpFigure (" + epoch.name + ")";

  // ---------------------------------------------------------------- fit result
  const InputFile fit(fitFile);
  Json result;
  try {
    result = Json::parse(fit.getText("_meta/fit/result"));
  } catch (const Json::exception& error) {
    throw JecSysError(fitFile + ": cannot read the fit summary (" + error.what() + ")");
  }
  const std::string etaBin = result.value("etaBin", "eta00-13");
  const std::string sysDir = "ratio/" + etaBin + "/sys/";
  const auto vpar = fit.get<TVectorD>(sysDir + "vpar");
  const auto emat = fit.get<TMatrixD>(sysDir + "emat");

  const Workspace ws = Workspace::read(result.at("workspace").get<std::string>());
  const std::unique_ptr<PhysicsModel> model = makePhysicsModel(ws.modelName(), ws.modelConfig());
  const Chi2Function chi2(ws, *model);
  const int nModel = chi2.nModelPar();
  if (vpar->GetNrows() != chi2.nPar() || emat->GetNrows() != chi2.nPar()) {
    throw JecSysError(fitFile + ": the fitted parameters do not match the workspace " + ws.path());
  }
  const double* par = vpar->GetMatrixArray();
  const double* theta = par + nModel;
  std::vector<double> ptMinOf(ws.channels().size(), 0);

  // Closure reference of the model (L1L2L3Res): the curve is model / jesRef, as the fit.
  const TH1D* jesRef = nullptr;
  for (const WorkspaceChannel& channel : ws.channels()) {
    if (channel.kind != ChannelKind::PfFraction && channel.jesRef) {
      jesRef = channel.jesRef.get();
      break;
    }
  }
  const bool wantsDoubly =
      std::find(config_.figures.begin(), config_.figures.end(), "doublyShifted") != config_.figures.end();
  if (wantsDoubly && !jesRef) {
    throw JecSysError(where + ": the doubly shifted figure needs a closure reference (corLevel L1L2L3Res)");
  }

  // ---------------------------------------------------------------- pre-fit file
  const InputFile prefit(epoch.forfit);
  const std::string dir = "ratio/" + etaBin + "/";

  // ---------------------------------------------------------------- style
  TStyle* const previousStyle = gStyle;
  const ConfigFile styleFile(inputs_.resolvePath(config_.tdrStyle));
  const TdrStyle style(styleFile.resolve(epoch.era, epoch.name), styleFile.path());
  style.setAsInChain();  // the macro ran after reprocess in the same ROOT session

  Keeper keep;  // declared before the canvases: destroyed after them
  std::vector<std::unique_ptr<TCanvas>> canvases;

  // JES bands (attributes as globalFitL3Res.C sets them).
  TH1D* herr = keep(prefit.get<TH1D>(dir + config_.jesBand));
  herr->SetLineWidth(2);
  herr->SetLineColor(kCyan + 3);
  herr->SetLineStyle(kDashed);
  herr->SetFillColor(kCyan + 1);
  herr->SetFillColorAlpha(herr->GetFillColor(), 0.8);
  TH1D* herrRef = keep(prefit.get<TH1D>(dir + config_.systematicBand));
  herrRef->SetLineWidth(2);
  herrRef->SetLineColor(kYellow + 3);
  herrRef->SetLineStyle(kDashed);
  herrRef->SetFillColorAlpha(config_.systematicFillColor, 0.8);

  // Inclusive jets times the JES of the reference IOV (was gij).
  TGraphErrors* incJets = nullptr;
  if (config_.incJetEnabled) {
    incJets = keep(prefit.get<TGraphErrors>(dir + config_.incJetGraph));
    std::unique_ptr<TH1D> refJes;
    if (epoch.isRefIov()) {
      refJes = prefit.get<TH1D>(dir + config_.incJetJesOfRefIov);
    } else {
      const std::string refFit = inputs_.postfitDir(inputs_.epoch(epoch.refIov)) + "/fit.root";
      if (!textTools::fileExists(refFit)) {
        throw JecSysError(where + ": the inclusive jets need the fit of the reference IOV " + epoch.refIov + " (" +
                          refFit + "); fit it first");
      }
      refJes = InputFile(refFit).get<TH1D>(dir + config_.incJetJesOfRefIovFit);
    }
    for (int i = 0; i != incJets->GetN(); ++i) {
      const double pt = incJets->GetX()[i];
      incJets->SetPoint(i, pt, incJets->GetY()[i] * refJes->GetBinContent(refJes->FindBin(pt)));
    }
    incJets->SetMarkerStyle(kFullDiamond);
    incJets->SetMarkerColor(kOrange + 2);
    incJets->SetLineStyle(kSolid);
    incJets->SetLineColor(kOrange + 2);
    incJets->SetFillStyle(1001);
    incJets->SetFillColor(kYellow + 1);
    incJets->SetMarkerSize(0.8);
  }

  // ---------------------------------------------------------------- post-fit graphs
  std::vector<std::string> methods, samples;
  std::vector<Series> series;
  for (std::size_t c = 0; c != ws.channels().size(); ++c) {
    const WorkspaceChannel& channel = ws.channels()[c];
    if (channel.kind == ChannelKind::PfFraction) continue;
    const std::size_t cut = channel.name.find('_');
    if (cut == std::string::npos) throw JecSysError(where + ": channel '" + channel.name + "' is not <method>_<sample>");
    Series s;
    s.method = channel.name.substr(0, cut);
    s.sample = channel.name.substr(cut + 1);
    if (std::find(methods.begin(), methods.end(), s.method) == methods.end()) methods.push_back(s.method);
    if (s.method == methods.front()) samples.push_back(s.sample);

    const TGraphErrors& data = *channel.data;
    const int n = data.GetN();
    s.original = keep(cloneOf(data, channel.name + "_original"));
    s.shifted = keep(cloneOf(data, channel.name + "_shifted"));
    const bool ptBalance = s.method == "ptchs";
    const double shift = config_.ptBalanceShift;
    const std::vector<PointResult> points = chi2.channels()[c]->evaluate(par, theta);
    const bool multijet = channel.kind == ChannelKind::Multijet;
    if (multijet) {
      const auto marker = config_.multijetDownMarkers.find(s.method);
      if (marker == config_.multijetDownMarkers.end()) {
        throw JecSysError(where + ": multijetDown.markers has no entry for method '" + s.method + "'");
      }
      s.down = keep(cloneOf(*channel.crecoil, channel.name + "_down"));
      s.down->Set(n);
      s.down->SetLineWidth(2);
      s.down->SetMarkerStyle(marker->second);
      s.down->SetMarkerColor(config_.multijetDownColor);
      s.down->SetLineColor(config_.multijetDownColor);
    }
    for (int i = 0; i != n; ++i) {
      const double pt = data.GetX()[i], y = data.GetY()[i];
      const double ex = data.GetEX()[i], ey = data.GetEY()[i];
      if (points[i].used) {
        // The macro's last chi2 call, at the fitted parameters.
        s.shifted->SetPoint(i, pt, points[i].value);
        if (multijet) {
          s.down->SetPoint(i, points[i].recoilPt, points[i].recoilValue);
          s.down->SetPointError(i, ex, ey);
        }
      } else {
        // Below the fit range: the pre-fit value, and the pT balance shift of the macro's
        // first canvas (c0) is never undone, so these points are shifted twice.
        const double recoilPt = multijet ? channel.crecoil->GetY()[i] * pt : 0;
        const double value = multijet ? herr->GetBinContent(herr->FindBin(recoilPt)) * y : y;
        s.shifted->SetPoint(i, ptBalance ? pt * shift : pt, value);
        if (multijet) {
          s.down->SetPoint(i, recoilPt, herr->GetBinContent(herr->FindBin(pt)) / y);
          s.down->SetPointError(i, ex, ey);
        }
      }
    }
    series.push_back(s);
  }
  if (series.empty()) throw JecSysError(where + ": the workspace has no response channels");
  if (series.size() != methods.size() * samples.size()) {
    throw JecSysError(where + ": every method must have the same samples");
  }
  const std::size_t nSamples = samples.size();

  // Post-fit points as drawn on the shifted canvas (c1), in drawing order; the doubly
  // shifted canvas multiplies copies of the same graphs.
  std::vector<TGraphErrors*> drawn;
  for (Series& s : series) {
    const bool ptBalance = s.method == "ptchs";
    if (s.down) {
      for (int j = s.down->GetN() - 1; j != -1; --j) {
        if (s.down->GetX()[j] > config_.multijetDownPtMax) s.down->RemovePoint(j);
      }
      if (ptBalance && config_.ptBalanceShift) {
        for (int j = 0; j != s.down->GetN(); ++j) {
          s.down->SetPoint(j, s.down->GetX()[j] * config_.ptBalanceShift, s.down->GetY()[j]);
        }
      }
      TGraphErrors* down = keep(cloneOf(*s.down, std::string(s.down->GetName()) + "_drawn"));
      down->SetMarkerSize(config_.multijetDownMarkerSize);
      drawn.push_back(down);
    }
    const auto st = config_.sampleStyles.find(s.sample);
    if (st != config_.sampleStyles.end() && st->second.lineWidth) s.shifted->SetLineWidth(*st->second.lineWidth);
    if (config_.maxUncertainty) {
      for (int i = s.shifted->GetN() - 1; i > 0; --i) {  // the first point is never removed
        if (s.shifted->GetEY()[i] > config_.maxUncertainty) s.shifted->RemovePoint(i);
      }
    }
    if (ptBalance && config_.ptBalanceShift) {
      for (int j = 0; j != s.shifted->GetN(); ++j) {
        s.shifted->SetPoint(j, s.shifted->GetX()[j] * config_.ptBalanceShift, s.shifted->GetY()[j]);
      }
    }
    if (st != config_.sampleStyles.end()) {
      if (st->second.markerSize) s.shifted->SetMarkerSize(*st->second.markerSize);
      if (st->second.color) {
        s.shifted->SetMarkerColor(*st->second.color);
        s.shifted->SetLineColor(*st->second.color);
      }
    }
    drawn.push_back(s.shifted);
  }

  // ---------------------------------------------------------------- fitted JES
  const double ptLow = config_.ptRange.first, ptHigh = config_.ptRange.second;
  // jesFit() of the macro: the model over the closure reference, at the fitted parameters.
  // (A TF1 of a C++ callable cannot be cloned: every copy is made here.)
  const auto makeJesFit = [&](const std::string& name) {
    const PhysicsModel* m = model.get();
    const auto jesFit = [m, jesRef](double* x, double* p) { return m->response(x[0], p) / interpolate(jesRef, x[0]); };
    TF1* f = keep(new TF1(name.c_str(), jesFit, ptLow, ptHigh, nModel, 1, TF1::EAddToList::kNo));
    for (int i = 0; i != nModel; ++i) f->SetParameter(i, par[i]);
    f->SetLineColor(kBlack);
    return f;
  };
  const TF1* jesCurve = makeJesFit("jesfit");

  // fitError(): the fitted JES + k * its uncertainty, from numerical derivatives with
  // steps of 0.1 sigma and the covariance of the model parameters.
  TF1* errorModel = makeJesFit("jesfitForError");
  const auto fitError = [errorModel, &emat](double x, double k) {
    const int n = errorModel->GetNpar();
    std::vector<double> df(n);
    for (int i = 0; i != n; ++i) {
      const double p = errorModel->GetParameter(i);
      const double dp = 0.1 * std::sqrt((*emat)(i, i));
      errorModel->SetParameter(i, p + dp);
      const double up = errorModel->Eval(x);
      errorModel->SetParameter(i, p - dp);
      const double down = errorModel->Eval(x);
      errorModel->SetParameter(i, p);
      df[i] = dp ? (up - down) / (2. * dp) : 0;
    }
    double sum = 0;
    for (int i = 0; i != n; ++i) {
      for (int j = 0; j != n; ++j) sum += (*emat)(i, j) * df[i] * df[j];
    }
    return errorModel->Eval(x) + k * std::sqrt(sum);
  };
  const auto errorCurve = [&](const std::string& name, double k, bool timesJesRef, int lineStyle) {
    std::function<double(double*, double*)> f = [fitError, jesRef, timesJesRef](double* x, double* p) {
      return fitError(x[0], p[0]) * (timesJesRef ? interpolate(jesRef, x[0]) : 1.);
    };
    TF1* curve = keep(new TF1(name.c_str(), f, ptLow, ptHigh, 1, 1, TF1::EAddToList::kNo));
    curve->SetNpx(1000);
    curve->SetLineStyle(lineStyle);
    curve->SetLineColor(jesCurve->GetLineColor());
    curve->SetParameter(0, k);
    return curve;
  };

  // ---------------------------------------------------------------- legends and texts
  const CmsLabel label{config_.cmsText, config_.extraText, config_.lumiText, config_.energyText};
  char chi2Text[128];
  std::snprintf(chi2Text, sizeof(chi2Text), "#chi^{2} / NDF = %1.1f / %d", result.at("chi2").get<double>(),
                result.at("ndf").get<int>());

  const auto addLegends = [&]() {
    // was legpf, legmf, legp, legm and legi of globalFitL3Res.C
    TLegend* legpf = keep(TdrStyle::legend(0.54, 0.805, 0.81, 0.845));
    legpf->AddEntry(series[0].original, " ", "PL");
    if (series[0].down) legpf->AddEntry(series[0].down, " ", "PL");
    TLegend* legmf = keep(TdrStyle::legend(0.62, 0.805, 0.90, 0.845));
    if (methods.size() == 2) {
      legmf->AddEntry(series[nSamples].original, " ", "PL");
      if (series[nSamples].down) legmf->AddEntry(series[nSamples].down, " ", "PL");
    }
    TLegend* legp = keep(TdrStyle::legend(0.54, 0.65, 0.81, 0.90));
    if (methods.front() == "ptchs") {
      legp->SetHeader(config_.ptBalanceHeader.c_str());
      for (std::size_t i = 0; i != nSamples; ++i) legp->AddEntry(series[i].original, " ", i == 0 ? "" : "PL");
    }
    TLegend* legm = keep(TdrStyle::legend(0.62, 0.65, 0.90, 0.90));
    const auto mpf = std::find(methods.begin(), methods.end(), "mpfchs1");
    if (mpf != methods.end() && methods.size() <= 2) {
      const std::size_t offset = (mpf - methods.begin()) * nSamples;
      legm->SetHeader(config_.mpfHeader.c_str());
      for (std::size_t i = 0; i != nSamples; ++i) {
        const auto text = config_.sampleLabels.find(samples[i]);
        if (text == config_.sampleLabels.end()) throw JecSysError(where + ": sampleLabels has no '" + samples[i] + "'");
        legm->AddEntry(series[i + offset].original, text->second.c_str(), i == 0 ? "" : "PL");
      }
    }
    legp->AddEntry(herr, " ", "FL");
    legm->AddEntry(herrRef, config_.systematicLabel.c_str(), "FL");
    if (incJets) {
      TLegend* legi = keep(TdrStyle::legend(0.62, 0.17, 0.90, 0.21));
      legi->AddEntry(incJets, config_.incJetLabel.c_str(), "PLE");
    }
  };

  const auto drawBand = [&](TH1D& band, const std::string& name, bool filled) {
    TH1D* copy = keep(cloneOf(band, name));
    if (!filled) copy->SetFillStyle(kNone);
    copy->Draw("SAME E5");
    keep(new TGraph(copy))->Draw("SAMEL");
  };

  const auto newCanvas = [&](const std::string& name, const std::pair<double, double>& yRange) {
    TH1D* frame = keep(new TH1D(("h_" + name).c_str(), (";" + config_.xTitle + ";" + config_.yTitle).c_str(),
                                static_cast<int>(ptHigh - ptLow), ptLow, ptHigh));
    frame->SetDirectory(nullptr);
    frame->SetMinimum(yRange.first);
    frame->SetMaximum(yRange.second);
    frame->GetXaxis()->SetMoreLogLabels();
    frame->GetXaxis()->SetNoExponent();
    canvases.emplace_back(style.squareCanvas(name, *frame, label));
    TCanvas* canvas = canvases.back().get();
    canvas->SetLogx();
    addLegends();
    TLatex tex;
    tex.SetNDC();
    tex.SetTextSize(0.045);
    tex.DrawLatex(0.20, 0.73, config_.selectionText.c_str());
    tex.DrawLatex(0.20, 0.17, chi2Text);
    return canvas;
  };

  const auto finish = [&](TCanvas& canvas, const std::string& path, std::vector<std::string>& written) {
    if (config_.unityLine) {
      TLine line;
      line.SetLineStyle(kDashed);
      line.DrawLine(ptLow, 1, ptHigh, 1);
    }
    canvas.RedrawAxis();
    canvas.SaveAs(path.c_str());
    written.push_back(path);
    std::cout << "Wrote " << path << "\n";
  };

  textTools::makeDirs(outDir);
  std::vector<std::string> written;

  // ---------------------------------------------------------------- shifted (c1)
  for (const std::string& figure : config_.figures) {
    if (figure != "shifted") continue;
    TCanvas* canvas = newCanvas("c1", config_.yRange);
    drawBand(*herr, "herr_c1", true);
    drawBand(*herrRef, "herr_ref_c1", true);
    if (incJets && config_.incJetInShifted) {
      TdrStyle::draw(*incJets, "Pz", kFullDiamond, kOrange + 2);
    }
    drawBand(*herr, "herr_c1_line", false);
    drawBand(*herrRef, "herr_ref_c1_line", false);
    // The macro drew copies (DrawClone) of its curves: a copy of a TF1 of compiled code
    // is evaluated by linear interpolation of Npx + 1 saved points, visible below 30 GeV.
    // Drawing copies here gives the same curves.
    TF1* curve = makeJesFit("jesfit_c1");
    curve->SetNpx(1000);
    curve->DrawClone("SAME");
    for (TGraphErrors* graph : drawn) graph->Draw("SAMEPz");
    errorCurve("fitError_down", -1, false, kDotted)->DrawClone("SAME");
    errorCurve("fitError_up", +1, false, kDotted)->DrawClone("SAME");
    finish(*canvas, outDir + "/globalFitL3res_shifted.pdf", written);
  }

  // ---------------------------------------------------------------- doubly shifted (c1d)
  for (const std::string& figure : config_.figures) {
    if (figure != "doublyShifted") continue;
    TH1D* herrDp = keep(prefit.get<TH1D>(dir + config_.newJesBand));
    const auto newJes = [herrDp](double* x, double*) { return herrDp->Interpolate(x[0]); };
    TF1* newJesFunction = keep(new TF1("newJES", newJes, ptLow, ptHigh, 0, 1, TF1::EAddToList::kNo));
    const auto timesNewJes = [herrDp](TGraphErrors& g) {
      for (int i = 0; i != g.GetN(); ++i) {
        const double f = herrDp->Interpolate(g.GetX()[i]);
        g.SetPoint(i, g.GetX()[i], g.GetY()[i] * f);
        g.SetPointError(i, g.GetEX()[i], g.GetEY()[i] * f);
      }
    };

    TCanvas* canvas = newCanvas("c1d", config_.doublyShiftedYRange);
    herrDp->SetLineWidth(2);
    herrDp->SetLineColor(kYellow + 3);
    herrDp->SetLineStyle(kDashed);
    herrDp->SetFillColorAlpha(kYellow + 1, 0.8);
    drawBand(*herrDp, "herr_dp_c1d", true);
    TH1D* herr1d = keep(cloneOf(*herr, "herr1d"));
    herr1d->Multiply(newJesFunction);
    drawBand(*herr1d, "herr1d_fill", true);
    TH1D* herrRef1d = keep(cloneOf(*herrRef, "herr_ref1d"));
    herrRef1d->Multiply(newJesFunction);
    herrRef1d->SetFillColorAlpha(kYellow + 1, 0.8);
    drawBand(*herrRef1d, "herr_ref1d_fill", true);
    if (incJets && config_.incJetInDoublyShifted) {
      TGraphErrors* incJets1d = keep(cloneOf(*incJets, "gij1d"));
      timesNewJes(*incJets1d);
      TdrStyle::draw(*incJets1d, "Pz", kFullDiamond, kOrange + 2);
    }
    drawBand(*herr1d, "herr1d_line", false);
    drawBand(*herrRef1d, "herr_ref1d_line", false);
    for (TGraphErrors* graph : drawn) {
      // multiplyGraph(g, origJES): data times the closure reference
      TGraphErrors* copy = keep(cloneOf(*graph, std::string(graph->GetName()) + "_1d"));
      for (int i = 0; i != copy->GetN(); ++i) {
        const double f = jesRef->Interpolate(copy->GetX()[i]);
        copy->SetPoint(i, copy->GetX()[i], copy->GetY()[i] * f);
        copy->SetPointError(i, copy->GetEX()[i], copy->GetEY()[i] * f);
      }
      copy->Draw("SAMEPz");
    }
    errorCurve("fitError1d_down", -1, true, kDotted)->DrawClone("SAME");
    errorCurve("fitError1d_up", +1, true, kDotted)->DrawClone("SAME");
    errorCurve("fitError1d_central", 0, true, kSolid)->DrawClone("SAME");
    finish(*canvas, outDir + "/globalFitL3res_doublyshifted.pdf", written);
  }

  canvases.clear();
  if (gROOT->GetListOfStyles()->FindObject(previousStyle)) previousStyle->cd();
  return written;
}
