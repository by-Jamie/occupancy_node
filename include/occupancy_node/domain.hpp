#pragma once

#include <memory>
#include <string>
#include <vector>
#include <optional>

namespace occupancy_node {

class OccupancyCounter {
public:
  virtual ~OccupancyCounter() = default;
  virtual int count() = 0;
  virtual double confidence() const = 0;
  virtual void setSimulatedCount(int count) = 0;
};

// Each simulated sensor has its own reading and confidence calibration.
class DoorCounter final : public OccupancyCounter {
public:
  DoorCounter(int reading, double confidence);
  int count() override;
  double confidence() const override;
  void setSimulatedCount(int count) override;
private:
  int reading_;
  double confidence_;
};
class BadgeReader final : public OccupancyCounter {
public:
  BadgeReader(int reading, double confidence);
  int count() override;
  double confidence() const override;
  void setSimulatedCount(int count) override;
private:
  int reading_;
  double confidence_;
};
class WifiCounter final : public OccupancyCounter {
public:
  WifiCounter(int reading, double confidence);
  int count() override;
  double confidence() const override;
  void setSimulatedCount(int count) override;
private:
  int reading_;
  double confidence_;
};

// Value object; validated at Building construction. No shared mutable state.
struct Settings {
  std::string building_id{"Engineering"};
  std::vector<std::string> location_aliases{"Building A"};
  int capacity{1500};
  double full_fraction{0.9};
  int evacuation_per_tick{100};
  int lockdown_severity{7};
  int event_min_attendance{100};
  double event_fraction{0.5};
  double stale_after_s{3.0};
  int door_count{300}, badge_count{290}, wifi_count{315};
  double door_confidence{0.5}, badge_confidence{0.3}, wifi_confidence{0.2};
  void validate() const;
};

class Building;
class OccupancyState {
public:
  virtual ~OccupancyState() = default;
  virtual void update(Building& b, int counted) = 0;
  virtual std::string name() const = 0;
  virtual bool evacuating() const { return false; }
};
class EmptyState final : public OccupancyState {
public:
  void update(Building&, int) override;
  std::string name() const override { return "EMPTY"; }
};
class PartialState final : public OccupancyState {
public:
  void update(Building&, int) override;
  std::string name() const override { return "PARTIAL"; }
};
class FullState final : public OccupancyState {
public:
  void update(Building&, int) override;
  std::string name() const override { return "FULL"; }
};
class EvacuatingState final : public OccupancyState {
public:
  void update(Building&, int) override;
  std::string name() const override { return "EVACUATING"; }
  bool evacuating() const override { return true; }
};

// Single-threaded domain context. Time arguments are monotonic seconds.
class Building final {
public:
  explicit Building(Settings settings);
  void tick(double now);
  bool setCount(const std::string& building, int count, double now, std::string& reason);
  bool observeFire(const std::string& location, bool active, double received);
  bool observeSecurity(const std::string& location, int severity, double received);
  bool observeEvent(const std::string& venue, int attendance, const std::string& status,
                    double received);
  bool matches(const std::string& location) const;
  int count() const { return count_; }
  int capacity() const { return settings_.capacity; }
  const std::string& id() const { return settings_.building_id; }
  std::string state() const { return state_->name(); }
  bool lockdown() const { return lockdown_; }
  bool fireActive() const { return fire_active_; }
  bool fireFresh(double now) const;
  bool securityFresh(double now) const;
  bool eventFresh(double now) const;
  bool healthy(double now) const;
  int fusedCount();
private:
  friend class EmptyState;
  friend class PartialState;
  friend class FullState;
  friend class EvacuatingState;
  bool full(int count) const;
  void transition(std::unique_ptr<OccupancyState> next);
  void applyState(int counted);
  bool startEvacuation();
  int allowedCount(int desired) const;
  void resetCounters(int count);
  bool fresh(const std::optional<double>& time, double now) const;
  Settings settings_;
  std::vector<std::unique_ptr<OccupancyCounter>> counters_;
  std::unique_ptr<OccupancyState> state_, pending_state_;
  int count_{0}, event_addition_{0};
  bool fire_active_{false}, evacuation_pending_{false}, lockdown_{false};
  std::optional<double> fire_time_, security_time_, event_time_;
};
}  // namespace occupancy_node
