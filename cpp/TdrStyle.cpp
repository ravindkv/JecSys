#include "TdrStyle.h"

#include <map>
#include <tuple>
#include <type_traits>
#include <utility>

#include "ConfigFile.h"
#include "JecSysError.h"
#include "TAttMarker.h"
#include "TCanvas.h"
#include "TFrame.h"
#include "TGraph.h"
#include "TH1D.h"
#include "TLatex.h"
#include "TLegend.h"
#include "TPad.h"
#include "TStyle.h"
#include "TextTools.h"

namespace {

using Json = nlohmann::json;

// One JSON argument as the parameter type of a setter. An integer is accepted for a
// floating-point parameter; a real number for an integer parameter is an error.
template <class T>
T convert(const Json& value, const std::string& where) {
  if constexpr (std::is_same_v<T, bool>) {
    if (value.is_boolean()) return value.get<bool>();
    if (value.is_number_integer()) return value.get<long long>() != 0;
  } else if constexpr (std::is_integral_v<T>) {
    if (value.is_number_integer()) return static_cast<T>(value.get<long long>());
  } else if constexpr (std::is_floating_point_v<T>) {
    if (value.is_number()) return static_cast<T>(value.get<double>());
  } else if constexpr (std::is_same_v<T, const char*>) {
    if (value.is_string()) return value.get_ref<const std::string&>().c_str();
  }
  throw JecSysError(where + ": argument " + value.dump() + " has the wrong type");
}

// Calls a setter with the converted arguments; with style == nullptr only converts them
// (the check at start-up).
using Setter = std::function<void(TStyle* style, const Json& arguments, const std::string& where)>;

template <class C, class... A, std::size_t... I>
void invoke(TStyle* style, void (C::*method)(A...), const Json& arguments, const std::string& where,
            std::index_sequence<I...>) {
  const std::tuple<std::decay_t<A>...> values{convert<std::decay_t<A>>(arguments[I], where)...};
  if (style) std::apply([&](auto... value) { (style->*method)(value...); }, values);
}

template <class C, class... A>
Setter setter(void (C::*method)(A...)) {
  return [method](TStyle* style, const Json& arguments, const std::string& where) {
    if (arguments.size() != sizeof...(A)) {
      throw JecSysError(where + ": expects " + std::to_string(sizeof...(A)) + " argument(s)");
    }
    invoke(style, method, arguments, where, std::index_sequence_for<A...>{});
  };
}

// The axis setters, (value, axis = "X") with the default of TStyle.h.
template <class V>
Setter axisSetter(void (TStyle::*method)(V, Option_t*)) {
  return [method](TStyle* style, const Json& arguments, const std::string& where) {
    if (arguments.size() != 1 && arguments.size() != 2) throw JecSysError(where + ": expects 1 or 2 arguments");
    const V value = convert<V>(arguments[0], where);
    const char* axis = arguments.size() == 2 ? convert<const char*>(arguments[1], where) : "X";
    if (style) (style->*method)(value, axis);
  };
}

#define JECSYS_SETTER(name) {#name, setter(&TStyle::name)}
#define JECSYS_AXIS_SETTER(name) {#name, axisSetter(&TStyle::name)}

// The TStyle setters a configuration may use. Add a line to allow another one.
const std::map<std::string, Setter>& setters() {
  static const std::map<std::string, Setter> table = {
      JECSYS_SETTER(SetCanvasBorderMode), JECSYS_SETTER(SetCanvasColor), JECSYS_SETTER(SetCanvasDefH),
      JECSYS_SETTER(SetCanvasDefW), JECSYS_SETTER(SetCanvasDefX), JECSYS_SETTER(SetCanvasDefY),
      JECSYS_SETTER(SetPadBorderMode), JECSYS_SETTER(SetPadColor), JECSYS_SETTER(SetPadGridX),
      JECSYS_SETTER(SetPadGridY), JECSYS_SETTER(SetGridColor), JECSYS_SETTER(SetGridStyle),
      JECSYS_SETTER(SetGridWidth), JECSYS_SETTER(SetFrameBorderMode), JECSYS_SETTER(SetFrameBorderSize),
      JECSYS_SETTER(SetFrameFillColor), JECSYS_SETTER(SetFrameFillStyle), JECSYS_SETTER(SetFrameLineColor),
      JECSYS_SETTER(SetFrameLineStyle), JECSYS_SETTER(SetFrameLineWidth), JECSYS_SETTER(SetHistLineColor),
      JECSYS_SETTER(SetHistLineStyle), JECSYS_SETTER(SetHistLineWidth), JECSYS_SETTER(SetEndErrorSize),
      JECSYS_SETTER(SetMarkerStyle), JECSYS_SETTER(SetOptFit), JECSYS_SETTER(SetFitFormat),
      JECSYS_SETTER(SetFuncColor), JECSYS_SETTER(SetFuncStyle), JECSYS_SETTER(SetFuncWidth),
      JECSYS_SETTER(SetOptDate), JECSYS_SETTER(SetOptFile),
      {"SetOptStat", setter(static_cast<void (TStyle::*)(Int_t)>(&TStyle::SetOptStat))},
      JECSYS_SETTER(SetStatColor), JECSYS_SETTER(SetStatFont), JECSYS_SETTER(SetStatFontSize),
      JECSYS_SETTER(SetStatTextColor), JECSYS_SETTER(SetStatFormat), JECSYS_SETTER(SetStatBorderSize),
      JECSYS_SETTER(SetStatH), JECSYS_SETTER(SetStatW), JECSYS_SETTER(SetPadTopMargin),
      JECSYS_SETTER(SetPadBottomMargin), JECSYS_SETTER(SetPadLeftMargin), JECSYS_SETTER(SetPadRightMargin),
      JECSYS_SETTER(SetOptTitle), JECSYS_AXIS_SETTER(SetTitleFont), JECSYS_AXIS_SETTER(SetTitleColor),
      JECSYS_SETTER(SetTitleTextColor), JECSYS_SETTER(SetTitleFillColor), JECSYS_SETTER(SetTitleFontSize),
      JECSYS_AXIS_SETTER(SetTitleSize), JECSYS_SETTER(SetTitleXOffset), JECSYS_SETTER(SetTitleYOffset),
      JECSYS_AXIS_SETTER(SetLabelColor), JECSYS_AXIS_SETTER(SetLabelFont), JECSYS_AXIS_SETTER(SetLabelOffset),
      JECSYS_AXIS_SETTER(SetLabelSize), JECSYS_AXIS_SETTER(SetAxisColor), JECSYS_SETTER(SetStripDecimals),
      JECSYS_AXIS_SETTER(SetTickLength), JECSYS_AXIS_SETTER(SetNdivisions), JECSYS_SETTER(SetPadTickX),
      JECSYS_SETTER(SetPadTickY), JECSYS_SETTER(SetOptLogx), JECSYS_SETTER(SetOptLogy), JECSYS_SETTER(SetOptLogz),
      {"SetPaperSize", setter(static_cast<void (TStyle::*)(Float_t, Float_t)>(&TStyle::SetPaperSize))},
      JECSYS_SETTER(SetHatchesLineWidth), JECSYS_SETTER(SetHatchesSpacing),
  };
  return table;
}

#undef JECSYS_SETTER
#undef JECSYS_AXIS_SETTER

}  // namespace

TdrStyle::TdrStyle(const nlohmann::json& settings, const std::string& where) {
  ConfigFile::checkKeys(settings, {"name", "title", "setters"}, where);
  name_ = ConfigFile::get<std::string>(settings, "name", where);
  title_ = ConfigFile::get<std::string>(settings, "title", where);
  const auto list = ConfigFile::get<nlohmann::json>(settings, "setters", where);
  if (!list.is_array()) throw JecSysError(where + ": 'setters' must be a list");
  for (const auto& entry : list) {
    if (!entry.is_array() || entry.empty() || !entry[0].is_string()) {
      throw JecSysError(where + ": a setter must be [\"Name\", arguments...], got " + entry.dump());
    }
    Call call{entry[0].get<std::string>(), nlohmann::json(entry.begin() + 1, entry.end())};
    const std::string context = where + ": " + entry.dump();
    const auto it = setters().find(call.setter);
    if (it == setters().end()) throw JecSysError(context + ": unknown TStyle setter (see TdrStyle.cpp)");
    it->second(nullptr, call.arguments, context);  // checks the arguments
    calls_.push_back(std::move(call));
  }
}

namespace {
// The current style when the first TdrStyle call of the process is made: ROOT's initial
// style ("Modern" by default), which the macros found at the start of their session.
TStyle* sessionStyle() {
  static TStyle* const style = gStyle;
  return style;
}
}  // namespace

void TdrStyle::set() const {
  sessionStyle();  // remembers the initial style before the first change
  auto* style = new TStyle(name_.c_str(), title_.c_str());  // owned by gROOT's list of styles
  for (const Call& call : calls_) setters().at(call.setter)(style, call.arguments, call.setter);
  style->cd();
}

void TdrStyle::setAsFirst() const {
  if (TStyle* initial = sessionStyle()) initial->cd();
  set();
}

void TdrStyle::setAsInChain() const {
  set();
  set();
}

// ---------------------------------------------------------------- canvas and helpers

TCanvas* TdrStyle::squareCanvas(const std::string& name, TH1D& frame, const CmsLabel& label) const {
  set();  // tdrCanvas() starts with setTDRStyle()
  const int width = 600, height = 600;
  const double top = 0.07 * height, bottom = 0.13 * height, left = 0.15 * width, right = 0.05 * width;
  auto* canvas = new TCanvas(name.c_str(), name.c_str(), 50, 50, width, height);
  canvas->SetFillColor(0);
  canvas->SetBorderMode(0);
  canvas->SetFrameFillStyle(0);
  canvas->SetFrameBorderMode(0);
  canvas->SetLeftMargin(left / width);
  canvas->SetRightMargin(right / width);
  canvas->SetTopMargin(top / height);
  canvas->SetBottomMargin(bottom / height);
  frame.GetYaxis()->SetTitleOffset(1.25);
  frame.GetXaxis()->SetTitleOffset(1.0);
  frame.Draw("AXIS");
  drawCmsLabel(*canvas, label);
  canvas->Update();
  canvas->RedrawAxis();
  canvas->GetFrame()->Draw();
  return canvas;
}

void TdrStyle::drawCmsLabel(TPad& pad, const CmsLabel& label) {
  // CMS_lumi(pad, iPeriod = 4, iPosX = 11) with the defaults of tdrstyle_mod15.C:
  // inside the frame, left aligned, no logo, with the extra text.
  const double cmsTextFont = 61, extraTextFont = 52;
  const double lumiTextSize = 0.6, lumiTextOffset = 0.2, cmsTextSize = 0.75;
  const double relPosX = 0.045, relPosY = 0.035, relExtraDY = 1.2, extraOverCmsTextSize = 0.76;
  const int align = 13;  // 10 * alignX (1: left) + alignY (3: top)

  const double l = pad.GetLeftMargin(), t = pad.GetTopMargin(), r = pad.GetRightMargin(),
               b = pad.GetBottomMargin();
  pad.cd();
  const std::string lumiText = label.lumiText + " (" + label.energyText + ")";

  TLatex latex;
  latex.SetNDC();
  latex.SetTextAngle(0);
  latex.SetTextColor(kBlack);
  const double extraTextSize = extraOverCmsTextSize * cmsTextSize;
  latex.SetTextFont(42);
  latex.SetTextAlign(31);
  latex.SetTextSize(lumiTextSize * t);
  latex.DrawLatex(1 - r, 1 - t + lumiTextOffset * t, lumiText.c_str());

  pad.cd();
  const double posX = l + relPosX * (1 - l - r);
  const double posY = 1 - t - relPosY * (1 - t - b);
  latex.SetTextFont(cmsTextFont);
  latex.SetTextSize(cmsTextSize * t);
  latex.SetTextAlign(align);
  latex.DrawLatex(posX, posY, label.cmsText.c_str());
  if (!label.extraText.empty()) {
    latex.SetTextFont(extraTextFont);
    latex.SetTextAlign(align);
    latex.SetTextSize(extraTextSize * t);
    latex.DrawLatex(posX, posY - relExtraDY * cmsTextSize * t, label.extraText.c_str());
  }
}

TLegend* TdrStyle::legend(double x1, double y1, double x2, double y2) {
  auto* legend = new TLegend(x1, y1, x2, y2, "", "brNDC");
  legend->SetFillStyle(kNone);
  legend->SetBorderSize(0);
  legend->SetTextSize(0.045);
  legend->Draw();
  return legend;
}

namespace {

template <class T>
void drawWithAttributes(T& object, const std::string& opt, int marker, int markerColor, int lineStyle,
                        int lineColor, int fillStyle, int fillColor) {
  object.SetMarkerStyle(marker);
  object.SetMarkerColor(markerColor);
  object.SetLineStyle(lineStyle);
  object.SetLineColor(lineColor == -1 ? markerColor : lineColor);
  object.SetFillStyle(fillStyle);
  object.SetFillColor(fillColor);
  object.Draw((opt + "SAME").c_str());
}

}  // namespace

void TdrStyle::draw(TGraph& graph, const std::string& opt, int marker, int markerColor, int lineStyle,
                    int lineColor, int fillStyle, int fillColor) {
  drawWithAttributes(graph, opt, marker, markerColor, lineStyle, lineColor, fillStyle, fillColor);
}

void TdrStyle::draw(TH1& hist, const std::string& opt, int marker, int markerColor, int lineStyle,
                    int lineColor, int fillStyle, int fillColor) {
  drawWithAttributes(hist, opt, marker, markerColor, lineStyle, lineColor, fillStyle, fillColor);
}

int TdrStyle::rootConstant(const std::string& name, const std::string& where) {
  static const std::map<std::string, int> constants = {
      {"kWhite", kWhite}, {"kBlack", kBlack}, {"kGray", kGray}, {"kRed", kRed}, {"kGreen", kGreen},
      {"kBlue", kBlue}, {"kYellow", kYellow}, {"kMagenta", kMagenta}, {"kCyan", kCyan}, {"kOrange", kOrange},
      {"kSpring", kSpring}, {"kTeal", kTeal}, {"kAzure", kAzure}, {"kViolet", kViolet}, {"kPink", kPink},
      {"kDot", kDot}, {"kPlus", kPlus}, {"kStar", kStar}, {"kCircle", kCircle}, {"kMultiply", kMultiply},
      {"kFullCircle", kFullCircle}, {"kFullSquare", kFullSquare}, {"kFullTriangleUp", kFullTriangleUp},
      {"kFullTriangleDown", kFullTriangleDown}, {"kOpenCircle", kOpenCircle}, {"kOpenSquare", kOpenSquare},
      {"kOpenTriangleUp", kOpenTriangleUp}, {"kOpenDiamond", kOpenDiamond}, {"kOpenCross", kOpenCross},
      {"kFullStar", kFullStar}, {"kOpenStar", kOpenStar}, {"kOpenTriangleDown", kOpenTriangleDown},
      {"kFullDiamond", kFullDiamond}, {"kFullCross", kFullCross}};
  const std::size_t plus = name.find('+');
  const std::string base = textTools::replaceAll(name.substr(0, plus), " ", "");
  const auto it = constants.find(base);
  if (it == constants.end()) throw JecSysError(where + ": unknown ROOT constant '" + name + "'");
  return it->second + (plus == std::string::npos ? 0 : textTools::toInt(name.substr(plus + 1), where + ": " + name));
}
