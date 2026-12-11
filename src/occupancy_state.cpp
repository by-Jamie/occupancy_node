#include "occupancy_node/building.hpp"
#include <memory>


namespace occupancy_node{
  /*
  Empty State - transitions to Partial or Full as occupancy increases.
  */
  void EmptyState::update(Building & b, int counted){
    if (b.fireAlarm()){
      b.requestState(std::make_unique<EvacuatingState>());
      return;
    }

    b.acceptCount(counted);

    if (b.isFull()){
      b.requestState(std::make_unique<FullState>());
    }
    else if (b.count() > 0){
      b.requestState(std::make_unique<PartialState>());
    }
  }



  /*
  Partial State - transitions to Empty or Full as occupancy changes.
  */
  void PartialState::update(Building & b, int counted){
    if (b.fireAlarm()){
      b.requestState(std::make_unique<EvacuatingState>());
      return;
    }

    b.acceptCount(counted);

    if (b.count() == 0){
      b.requestState(std::make_unique<EmptyState>());
    }
    else if (b.isFull()){
      b.requestState(std::make_unique<FullState>());
    }
  }



  /*
  Full State - transitions to Empty or Partial as occupancy decreases.
  */
  void FullState::update(Building & b, int counted){
    if (b.fireAlarm()){
      b.requestState(std::make_unique<EvacuatingState>());
      return;
    }

    b.acceptCount(counted);

    if (b.count() == 0){
      b.requestState(std::make_unique<EmptyState>());
    }
    else if (!b.isFull()){
      b.requestState(std::make_unique<PartialState>());
    }
  }



  /*
  Evacuating State - ignores incoming counter readings and continues
  evacuation until the building is empty, even if the alarm clears early.
  */
  void EvacuatingState::update(Building & b, int /*counted*/){
    b.evacuate();

    if (b.count() == 0 && !b.fireAlarm()){
      b.requestState(std::make_unique<EmptyState>());
    }
  }
}  // namespace occupancy_node