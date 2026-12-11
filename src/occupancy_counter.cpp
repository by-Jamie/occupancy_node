#include "occupancy_node/occupancy_counter.hpp"

#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>


namespace occupancy_node
{
  namespace{
    void validateConfidence(double confidence){
      if (!std::isfinite(confidence) || confidence <= 0.0 || confidence > 1.0){
        throw std::invalid_argument("counter confidence must be in (0, 1]");
      }
    }


    int observedCount(int reference, int bias, bool exact){
      std::int64_t reading = reference;

      if (!exact && reference != 0){
        reading += bias;
      }

      if (reading < 0){
        return 0;
      }

      if (reading > std::numeric_limits<int>::max()){
        return std::numeric_limits<int>::max();
      }

      return static_cast<int>(reading);
    }
  }



  /*
  DoorCounter - estimates occupancy from entries and exits.
  */
  DoorCounter::DoorCounter(double confidence, int bias) : confidence_(confidence), bias_(bias){
    validateConfidence(confidence_);
  }


  int DoorCounter::count(){
    return static_cast<int>(entries_ - exits_);
  }


  double DoorCounter::confidence() const{
    return confidence_;
  }


  void DoorCounter::simulate(int occupants, bool exact){
    const int observed = observedCount(occupants, bias_, exact);
    const std::int64_t change = static_cast<std::int64_t>(observed) - count();

    // Prevent overflow without changing the net occupant count.
    if (entries_ > std::numeric_limits<std::int64_t>::max() / 2){
      entries_ = count();
      exits_ = 0;
    }

    if (change >= 0){
      entries_ += change;
    }
    else{
      exits_ -= change;
    }
  }



  /*
  BadgeReader - estimates occupancy from active access badges.
  */
  BadgeReader::BadgeReader(double confidence, int bias) : confidence_(confidence), bias_(bias){
    validateConfidence(confidence_);
  }


  int BadgeReader::count(){
    return active_badges_;
  }


  double BadgeReader::confidence() const{
    return confidence_;
  }


  void BadgeReader::simulate(int occupants, bool exact){
    active_badges_ = observedCount(occupants, bias_, exact);
  }



  /*
  WifiCounter - estimates occupancy from connected devices.
  */
  WifiCounter::WifiCounter(double confidence, int bias, int devices_per_person) : confidence_(confidence), bias_(bias), devices_per_person_(devices_per_person){
    validateConfidence(confidence_);

    if (devices_per_person_ <= 0){
      throw std::invalid_argument("devices_per_person must be positive");
    }
  }


  int WifiCounter::count(){
    return static_cast<int>(devices_ / devices_per_person_);
  }


  double WifiCounter::confidence() const{
    return confidence_;
  }


  void WifiCounter::simulate(int occupants, bool exact){
    const int observed = observedCount(occupants, bias_, exact);
    devices_ = static_cast<std::int64_t>(observed) * devices_per_person_;
  }



  /*
  CounterFusion - combines counter readings using a confidence-weighted average.
  */
  void CounterFusion::add(std::unique_ptr<OccupancyCounter> counter){
    if (!counter){
      throw std::invalid_argument("null counter");
    }

    counters_.push_back(std::move(counter));
  }


  int CounterFusion::estimate(int reference, bool exact){
    double weighted_sum = 0.0;
    double total_confidence = 0.0;

    // Access each counter polymorphically through the base class.
    for (const auto & counter : counters_){
      counter->simulate(reference, exact);

      const double weight = counter->confidence();
      validateConfidence(weight);

      int reading = counter->count();

      if (reading < 0){
        reading = 0;
      }

      weighted_sum += reading * weight;
      total_confidence += weight;
    }

    if (total_confidence == 0.0){
      throw std::logic_error("no occupancy counters configured");
    }

    return static_cast<int>(std::lround(weighted_sum / total_confidence));
  }
}  // namespace occupancy_node