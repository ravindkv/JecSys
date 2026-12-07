#pragma once
// The CMS TDR plot style and its small helpers (were setTDRStyle(), tdrCanvas(),
// CMS_lumi(), tdrLeg() and tdrDraw() of tdrstyle_mod15.C). Shared by the input creation,
// whose histograms and graphs take their default attributes from the style, and by the
// figures of the fit stage (DpFigure).
//
// The style itself comes from input/config/TdrStyle.json: a list of TStyle setters and
// their arguments, applied in this order.
#include <functional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

class TCanvas;
class TGraph;
class TH1;
class TH1D;
class TLegend;
class TPad;
class TStyle;

// The labels CMS_lumi() draws: "CMS" and "Preliminary" in the frame (top left), and
// "<lumi> (<energy>)" above the frame (right).
struct CmsLabel {
  std::string cmsText = "CMS";
  std::string extraText = "Preliminary";
  std::string lumiText;    // "2018, 59.8 fb^{-1}"
  std::string energyText;  // "13 TeV"
};

class TdrStyle {
 public:
  // Settings of input/config/TdrStyle.json (already resolved for an epoch). Every setter
  // name, argument count and argument type is checked here.
  TdrStyle(const nlohmann::json& settings, const std::string& where);

  // One setTDRStyle() call: a new TStyle (it replaces the previous one of the same name,
  // owned by gROOT) with every setter applied, made the current style.
  void set() const;

  // The style of the first setTDRStyle() call in a fresh ROOT session (reprocess, the
  // first step of the chain): the new TStyle takes its axis defaults from the style that
  // is current then, ROOT's initial style. Also right when an earlier epoch of the same
  // process has made other styles current.
  void setAsFirst() const;

  // The style the macro chain has from its second setTDRStyle() call on. In one ROOT
  // session reprocess and softrad3 call setTDRStyle() three times. From the second call
  // on, the TStyle constructor deletes the previous "tdrStyle" (the current gStyle), so
  // TStyle::Reset copies the axis defaults from ROOT's last predefined style. A step that
  // runs after reprocess therefore needs two calls; more calls change nothing.
  void setAsInChain() const;

  // tdrCanvas(name, frame, 4, 11, kSquare): a 600 x 600 canvas with the TDR margins
  // (after one more set()), the frame drawn with "AXIS" and the CMS labels. The caller
  // owns the canvas.
  TCanvas* squareCanvas(const std::string& name, TH1D& frame, const CmsLabel& label) const;

  // CMS_lumi(pad, 4, 11): the CMS labels inside the frame, top left.
  static void drawCmsLabel(TPad& pad, const CmsLabel& label);

  // tdrLeg(): a legend without fill and border, text size 0.045, drawn in the current
  // pad. The caller owns it.
  static TLegend* legend(double x1, double y1, double x2, double y2);

  // tdrDraw(): sets the marker, line and fill attributes and draws with opt + "SAME".
  // lineColor -1 means the marker colour. Defaults as in the macro: kSolid (1), fill
  // style 1001, kYellow+1 (401).
  static void draw(TGraph& graph, const std::string& opt, int marker, int markerColor, int lineStyle = 1,
                   int lineColor = -1, int fillStyle = 1001, int fillColor = 401);
  static void draw(TH1& hist, const std::string& opt, int marker, int markerColor, int lineStyle = 1,
                   int lineColor = -1, int fillStyle = 1001, int fillColor = 401);

  // The value of a ROOT colour or marker constant, with an optional offset: "kRed+1",
  // "kFullCircle". Throws JecSysError (naming `where`) for an unknown name.
  static int rootConstant(const std::string& name, const std::string& where);

 private:
  struct Call {
    std::string setter;
    nlohmann::json arguments;
  };
  std::string name_, title_;
  std::vector<Call> calls_;
};
