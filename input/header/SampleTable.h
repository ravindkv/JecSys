#pragma once
// The samples of Reprocess (input-json "samples", in processing order) and their product
// table: which tier, eta bin, type and alpha exist for each sample.
#include <map>
#include <string>
#include <vector>

#include "ReprocessSettings.h"

class SampleTable {
 public:
  explicit SampleTable(const ReprocessSettings& settings);

  const std::vector<std::string>& names() const { return names_; }
  // True if the product table has (tier, eta bin, type) for the sample.
  bool has(const std::string& sample, const std::string& tier, int etaBin, const std::string& type) const;
  bool hasAlpha(const std::string& sample, double alpha) const;

 private:
  std::vector<std::string> names_;
  std::map<std::string, ReprocessSettings::Product> products_;
};
