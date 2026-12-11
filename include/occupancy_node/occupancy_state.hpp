#ifndef OCCUPANCY_NODE__OCCUPANCY_STATE_HPP_
#define OCCUPANCY_NODE__OCCUPANCY_STATE_HPP_


#include <string>


namespace occupancy_node
{
  class Building;


  /*
  Defines the common interface for all occupancy states.
  */
  class OccupancyState{
    public:
    virtual ~OccupancyState() = default;

    virtual void update(Building & b, int counted) = 0;
    virtual std::string name() const = 0;
    virtual bool isEvacuating() const { return false; }
  };


  /*
  Building with no occupants.
  */
  class EmptyState : public OccupancyState{
    public:
    void update(Building & b, int counted) override;

    std::string name() const override { return "EMPTY"; }
  };


  /*
  Occupied building below the full occupancy threshold.
  */
  class PartialState : public OccupancyState{
    public:
    void update(Building & b, int counted) override;

    std::string name() const override { return "PARTIAL"; }
  };


  /*
  Building at or above the configured full occupancy threshold.
  */
  class FullState : public OccupancyState{
    public:
    void update(Building & b, int counted) override;

    std::string name() const override { return "FULL"; }
  };


  /*
  Handles the evacuation of occupants during a fire alarm,
  ignoring normal occupancy readings until evacuation is finished.
  */
  class EvacuatingState : public OccupancyState{
    public:
    void update(Building & b, int counted) override;

    std::string name() const override { return "EVACUATING"; }
    bool isEvacuating() const override { return true; }
  };
}  // namespace occupancy_node

#endif