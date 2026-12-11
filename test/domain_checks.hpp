#ifndef OCCUPANCY_NODE_TEST_DOMAIN_CHECKS_HPP_
#define OCCUPANCY_NODE_TEST_DOMAIN_CHECKS_HPP_

#include "occupancy_node/building.hpp"
#include "occupancy_node/occupancy_counter.hpp"

#include <memory>
#include <stdexcept>
#include <string>
#include <limits>


namespace domain_checks{
  using namespace occupancy_node;

  inline void require(bool condition, const char * message){
    if (!condition){
      throw std::runtime_error(message);
    }
  }


  inline CounterFusion fusion(){
    CounterFusion result;

    result.add(std::make_unique<DoorCounter>(0.9, 0));
    result.add(std::make_unique<BadgeReader>(0.8, -6));
    result.add(std::make_unique<WifiCounter>(0.6, 8, 2));

    return result;
  }



  /* Counter tests */

  inline void weightedFusion(){
    CounterFusion counters;

    counters.add(std::make_unique<DoorCounter>(0.9, 0));
    counters.add(std::make_unique<BadgeReader>(0.8, 10));
    counters.add(std::make_unique<WifiCounter>(0.6, 25, 2));

    require(counters.estimate(100) == 110,
      "weighted mean should round to 110");

    require(counters.estimate(1200, true) == 1200,
      "exact injection must survive fusion");

    require(counters.estimate(0) == 0,
      "empty sensors must all read zero");
  }


  inline void individualCounters(){
    DoorCounter door(0.9, 0);
    BadgeReader badge(0.8, -6);
    WifiCounter wifi(0.6, 8, 2);

    door.simulate(100, false);
    door.simulate(90, false);
    badge.simulate(100, false);
    wifi.simulate(100, false);

    require(door.count() == 90 && badge.count() == 94 && wifi.count() == 108,
      "door exit, badge and wifi readings differ as configured");

    door.simulate(120, true);

    require(door.count() == 120,
      "door re-entry updates net count");
  }



  /* State transition tests */

  inline void stateBoundaries(){
    Building building("Engineering", 1500, 0.9, 100.0);

    require(building.stateName() == "EMPTY", "starts empty");

    building.update(1, 1.0);
    require(building.stateName() == "PARTIAL", "one occupant is partial");

    building.update(1349, 1.0);
    require(building.stateName() == "PARTIAL", "below 90 percent is partial");

    building.update(1350, 1.0);
    require(building.stateName() == "FULL", "90 percent is full");

    building.update(9999, 1.0);
    require(building.count() == 1500, "capacity bounds count");

    building.update(100, 1.0);
    require(building.stateName() == "PARTIAL", "full can transition to partial");

    building.update(-100, 1.0);
    require(building.count() == 0 && building.stateName() == "EMPTY", "T1: empty");

    building.update(1500, 1.0);
    require(building.stateName() == "FULL", "empty can transition directly to full");

    building.update(0, 1.0);
    require(building.stateName() == "EMPTY", "full can transition directly to empty");
  }



  /* Evacuation tests */

  inline void evacuation(){
    Building building("Engineering", 1500, 0.9, 100.0);
    auto counters = fusion();

    building.update(counters.estimate(1200, true), 0.0);
    building.setFireAlarm(true);
    building.update(1500, 0.0);

    require(building.isEvacuating() && building.count() == 1200,
      "fire enters evacuation immediately");

    for (int i = 1; i <= 12; ++i){
      building.update(1500, 1.0);

      require(building.count() == 1200 - i * 100,
        "evacuation ignores new entries");
    }

    require(building.stateName() == "EVACUATING",
      "alarm remains active at zero");

    building.update(1500, 1.0);
    require(building.count() == 0, "no negative count or re-entry during alarm");

    building.setFireAlarm(false);
    building.update(1500, 1.0);

    require(building.stateName() == "EMPTY" && building.count() == 0,
      "clear at zero ends evacuation");
  }


  inline void earlyClearAndFractionalRate(){
    Building building("Engineering", 10, 0.9, 1.5);

    building.update(3, 0.0);
    building.setFireAlarm(true);
    building.update(3, 0.0);
    building.setFireAlarm(false);

    building.update(9, 1.0);
    require(building.count() == 2 && building.isEvacuating(),
      "early clear does not cancel evacuation");

    building.update(9, 1.0);
    require(building.count() == 0 && building.stateName() == "EMPTY",
      "fractional evacuation carries remainder");
  }



  /* Lockdown test */

  inline void lockdown(){
    Building building("Engineering", 1500, 0.9, 100.0);

    building.update(500, 0.0);
    building.setLockdown(true);

    building.update(1000, 1.0);
    require(building.lockdown() && building.count() == 500,
      "lockdown restricts entry");

    building.update(300, 1.0);
    require(building.count() == 300, "lockdown allows exit");

    building.setFireAlarm(true);
    building.update(300, 0.0);
    building.update(300, 1.0);

    require(building.count() == 200 && building.isEvacuating(),
      "fire takes priority over lockdown");
  }


  inline void emptyFire(){
    Building building("Engineering", 1500, 0.9, 100.0);

    building.setFireAlarm(true);
    building.update(1000, 0.0);

    require(building.isEvacuating() && building.count() == 0,
      "fire prevents entry into empty building");
  }



  /* Validation tests */

  inline void invalidConfiguration(){
    bool caught = false;

    try{
      Building invalid("Engineering", 0, 0.9, 100.0);
    }
    catch (const std::invalid_argument &){
      caught = true;
    }

    require(caught, "zero capacity rejected");


    caught = false;

    try{
      DoorCounter invalid(0.0, 0);
    }
    catch (const std::invalid_argument &){
      caught = true;
    }

    require(caught, "zero confidence rejected");


    caught = false;

    try{
      WifiCounter invalid(0.6, 0, 0);
    }
    catch (const std::invalid_argument &){
      caught = true;
    }

    require(caught, "zero devices per person rejected");


    caught = false;

    try{
      CounterFusion empty;
      empty.estimate(10);
    }
    catch (const std::logic_error &){
      caught = true;
    }

    require(caught, "empty fusion rejected");
  }


  inline void largeReadings(){
    auto counters = fusion();
    const int maximum = std::numeric_limits<int>::max();

    require(counters.estimate(maximum, true) == maximum,
      "large exact reading does not overflow");

    require(counters.estimate(0, true) == 0,
      "large door exit does not overflow");
  }

}  // namespace domain_checks

#endif