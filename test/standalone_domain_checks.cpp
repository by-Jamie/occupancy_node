#include "domain_checks.hpp"

#include <exception>
#include <iostream>
#include <utility>


int main(){
  using namespace domain_checks;

  const std::pair<const char *, void (*)()> checks[] = {
    {"Weighted fusion",                       weightedFusion},
    {"Individual counters",                  individualCounters},
    {"State boundaries",                      stateBoundaries},
    {"Evacuation",                            evacuation},
    {"Early clear and fractional evacuation", earlyClearAndFractionalRate},
    {"Lockdown",                              lockdown},
    {"Empty building fire",                   emptyFire},
    {"Invalid configuration",                 invalidConfiguration},
    {"Large readings",                        largeReadings}
  };

  int passed = 0;
  const int total = static_cast<int>(sizeof(checks) / sizeof(checks[0]));

  for (const auto & check : checks){
    try{
      check.second();
      ++passed;

      std::cout << "PASS: " << check.first << '\n';
    }
    catch (const std::exception & error){
      std::cerr << "FAIL: " << check.first << ": " << error.what() << '\n';
    }
  }

  std::cout << passed << "/" << total << " checks passed\n";

  return passed == total ? 0 : 1;
}