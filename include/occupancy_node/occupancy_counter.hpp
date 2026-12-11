#ifndef OCCUPANCY_NODE__OCCUPANCY_COUNTER_HPP_
#define OCCUPANCY_NODE__OCCUPANCY_COUNTER_HPP_


#include <cstdint>
#include <memory>
#include <vector>


namespace occupancy_node
{
  /*
  Abstract base class defining the common interface for occupancy counters.
  */ 
  class OccupancyCounter{
    public:
    virtual ~OccupancyCounter() = default;

    virtual int count() = 0;
    virtual double confidence() const = 0;
    virtual void simulate(int occupants, bool exact) = 0;
  };



  /*
  Estimates occupancy using the number of entries and exits.
  */
  class DoorCounter : public OccupancyCounter{
    public:
    DoorCounter(double confidence, int bias);

    int count() override;
    double confidence() const override;
    void simulate(int occupants, bool exact) override;


    private:
    // Counter configuration
    double confidence_;
    int bias_;

    // Simulated door readings
    std::int64_t entries_{0};
    std::int64_t exits_{0};
  };



  /*
  Estimates occupancy using the number of active access badges.
  */
  class BadgeReader : public OccupancyCounter{
    public:
    BadgeReader(double confidence, int bias);

    int count() override;
    double confidence() const override;
    void simulate(int occupants, bool exact) override;


    private:
    // Counter configuration
    double confidence_;
    int bias_;

    // Simulated badge readings
    int active_badges_{0};
  };



  /*
  Estimates occupancy using the number of connected Wi-Fi devices.
  */
  class WifiCounter : public OccupancyCounter{
    public:
    WifiCounter(double confidence, int bias, int devices_per_person);

    int count() override;
    double confidence() const override;
    void simulate(int occupants, bool exact) override;

    private:
    // Counter configuration
    double confidence_;
    int bias_;
    int devices_per_person_;

    // Simulated Wi-Fi readings
    std::int64_t devices_{0};
  };



  /*
  Combines counter readings using a confidence-weighted average.
  */
  class CounterFusion{
    public:
    void add(std::unique_ptr<OccupancyCounter> counter);
    int estimate(int reference, bool exact = false);
    
    
    private:
    // Store and manage counters through base-class pointers.
    std::vector<std::unique_ptr<OccupancyCounter>> counters_;
  };
}  // namespace occupancy_node

#endif