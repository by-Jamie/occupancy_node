#ifndef OCCUPANCY_NODE__BUILDING_HPP_
#define OCCUPANCY_NODE__BUILDING_HPP_


#include "occupancy_node/occupancy_state.hpp"
#include <memory>
#include <string>


namespace occupancy_node
{
  /*
  Stores building information
  Delegates state-specific behaviour to the current OccupancyState obj
  */
  class Building{

    public:
    Building(std::string id, int capacity, double full_fraction, double evacuation_rate);
    void update(int counted, double seconds);
    

    // Fire and Security State
    void setFireAlarm(bool active)     {fire_alarm_ = active;}
    void setLockdown(bool active)      {lockdown_ = active;}
    

    // Assessors for private building data
    const std::string & id() const     {return id_;}
    int count() const                  {return count_;}
    int capacity() const               {return capacity_;}
    bool lockdown() const              {return lockdown_;}
    bool fireAlarm() const             {return fire_alarm_;}


    // Query current state
    bool isEvacuating() const          {return state_->isEvacuating();}
    std::string stateName() const      {return state_->name();}
    

    
    private:
    friend class EmptyState;
    friend class PartialState;
    friend class FullState;
    friend class EvacuatingState;

    // Internal building operations
    void acceptCount(int counted);
    bool isFull() const;
    void requestState(std::unique_ptr<OccupancyState> next);
    void evacuate();

    // Building config
    std::string id_;
    int capacity_;
    double full_fraction_;
    double evacuation_rate_;

    // Current building information
    int count_{0};
    bool fire_alarm_{false};
    bool lockdown_{false};

    // Evacuation Timing
    double elapsed_{0.0};
    double evacuation_remainder_{0.0};

    std::unique_ptr<OccupancyState> state_;
    std::unique_ptr<OccupancyState> pending_state_;
  };
}  // namespace occupancy_node

#endif