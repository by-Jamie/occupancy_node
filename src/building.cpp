#include "occupancy_node/building.hpp"

#include <cmath>
#include <stdexcept>
#include <utility>


namespace occupancy_node{
  Building::Building(std::string id, int capacity, double full_fraction, double evacuation_rate)
    : id_(std::move(id)),
      capacity_(capacity),
      full_fraction_(full_fraction),
      evacuation_rate_(evacuation_rate),
      state_(std::make_unique<EmptyState>()){

    if (id_.empty() || capacity_ <= 0 ||
        !std::isfinite(full_fraction_) ||
        full_fraction_ <= 0.0 || full_fraction_ > 1.0 ||
        !std::isfinite(evacuation_rate_) ||
        evacuation_rate_ <= 0.0){

      throw std::invalid_argument("invalid building configuration");
    }
  }

  

  void Building::update(int counted, double seconds){
    if (!std::isfinite(seconds) || seconds < 0.0){
      throw std::invalid_argument("invalid elapsed time");
    }

    elapsed_ = seconds;
    state_->update(*this, counted);

    // Change state only after the current state's update has finished.
    if (pending_state_){
      state_ = std::move(pending_state_);
    }
  }



  void Building::acceptCount(int counted){
    if (counted < 0){
      counted = 0;
    }
    else if (counted > capacity_){
      counted = capacity_;
    }

    // Lockdown allows exits but prevents new entries.
    if (lockdown_ && counted > count_){
      return;
    }

    count_ = counted;
  }

  bool Building::isFull() const{
    return static_cast<double>(count_) / capacity_ >= full_fraction_;
  }



  void Building::requestState(std::unique_ptr<OccupancyState> next){
    pending_state_ = std::move(next);
  }



  void Building::evacuate(){
    const double amount = evacuation_rate_ * elapsed_ + evacuation_remainder_;

    if (amount >= count_){
      count_ = 0;
      evacuation_remainder_ = 0.0;
      return;
    }

    const int leaving = static_cast<int>(amount);
    count_ -= leaving;

    // Carry fractional evacuation amounts into the next update.
    evacuation_remainder_ = amount - leaving;
  }
}  // namespace occupancy_node