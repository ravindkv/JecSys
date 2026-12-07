#include "SampleTable.h"

SampleTable::SampleTable(const ReprocessSettings& settings)
    : names_(settings.samples), products_(settings.products) {}

bool SampleTable::has(const std::string& sample, const std::string& tier, int etaBin, const std::string& type) const {
  const ReprocessSettings::Product& p = products_.at(sample);
  return p.tiers.count(tier) && p.etaBins.count(etaBin) && p.types.count(type);
}

bool SampleTable::hasAlpha(const std::string& sample, double alpha) const {
  return products_.at(sample).alphas.count(alpha) != 0;
}
