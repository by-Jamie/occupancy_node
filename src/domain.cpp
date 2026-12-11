#include "occupancy_node/domain.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace occupancy_node {
namespace {
void validateReading(int reading, double confidence) {
  if (reading < 0 || !std::isfinite(confidence) || confidence <= 0.0 || confidence > 1.0) {
    throw std::invalid_argument("invalid sensor reading or confidence");
  }
}
void validateCount(int count) {
  if (count < 0) { throw std::invalid_argument("negative sensor reading"); }
}
}  // namespace

DoorCounter::DoorCounter(int reading, double confidence)
: reading_(reading), confidence_(confidence) { validateReading(reading, confidence); }
int DoorCounter::count() { return reading_; }
double DoorCounter::confidence() const { return confidence_; }
void DoorCounter::setSimulatedCount(int count) { validateCount(count); reading_ = count; }

BadgeReader::BadgeReader(int reading, double confidence)
: reading_(reading), confidence_(confidence) { validateReading(reading, confidence); }
int BadgeReader::count() { return reading_; }
double BadgeReader::confidence() const { return confidence_; }
void BadgeReader::setSimulatedCount(int count) { validateCount(count); reading_ = count; }

WifiCounter::WifiCounter(int reading, double confidence)
: reading_(reading), confidence_(confidence) { validateReading(reading, confidence); }
int WifiCounter::count() { return reading_; }
double WifiCounter::confidence() const { return confidence_; }
void WifiCounter::setSimulatedCount(int count) { validateCount(count); reading_ = count; }

void Settings::validate() const {
  const auto fraction = [](double x) { return std::isfinite(x) && x > 0 && x <= 1; };
  if (building_id.empty() || capacity <= 0 || !fraction(full_fraction) ||
      evacuation_per_tick <= 0 || lockdown_severity < 1 || lockdown_severity > 10 ||
      event_min_attendance <= 0 || !fraction(event_fraction) ||
      !std::isfinite(stale_after_s) || stale_after_s <= 0 || stale_after_s > 3.0 ||
      door_count > capacity || badge_count > capacity || wifi_count > capacity ||
      std::any_of(location_aliases.begin(), location_aliases.end(),
                  [](const auto& alias) { return alias.empty(); })) {
    throw std::invalid_argument("invalid building configuration");
  }
  validateReading(door_count, door_confidence);
  validateReading(badge_count, badge_confidence);
  validateReading(wifi_count, wifi_confidence);
}

Building::Building(Settings settings) : settings_(std::move(settings)),
  state_(std::make_unique<EmptyState>()) {
  settings_.validate();
  counters_.push_back(std::make_unique<DoorCounter>(settings_.door_count, settings_.door_confidence));
  counters_.push_back(std::make_unique<BadgeReader>(settings_.badge_count, settings_.badge_confidence));
  counters_.push_back(std::make_unique<WifiCounter>(settings_.wifi_count, settings_.wifi_confidence));
  applyState(fusedCount());
}

int Building::fusedCount() {
  double weighted = 0.0, weights = 0.0;
  for (const auto& sensor : counters_) {
    weighted += sensor->count() * sensor->confidence();
    weights += sensor->confidence();
  }
  return static_cast<int>(std::lround(weighted / weights));
}

bool Building::matches(const std::string& location) const {
  return location == id() || std::find(settings_.location_aliases.begin(),
    settings_.location_aliases.end(), location) != settings_.location_aliases.end();
}
bool Building::fresh(const std::optional<double>& time, double now) const {
  return time && now >= *time && now - *time <= settings_.stale_after_s;
}
bool Building::fireFresh(double now) const { return fresh(fire_time_, now); }
bool Building::securityFresh(double now) const { return fresh(security_time_, now); }
bool Building::eventFresh(double now) const { return fresh(event_time_, now); }
bool Building::healthy(double now) const {
  return fireFresh(now) && securityFresh(now) && eventFresh(now);
}
bool Building::observeFire(const std::string& location, bool active, double received) {
  if (!matches(location) || !std::isfinite(received) ||
      (fire_time_ && received < *fire_time_)) { return false; }
  fire_time_ = received;
  if (active && !fire_active_) { evacuation_pending_ = true; event_addition_ = 0; }
  fire_active_ = active;
  return true;
}
bool Building::observeSecurity(const std::string& location, int severity, double received) {
  if (!matches(location) || severity < 0 || severity > 10 || !std::isfinite(received) ||
      (security_time_ && received < *security_time_)) { return false; }
  security_time_ = received;
  lockdown_ = severity >= settings_.lockdown_severity;
  return true;
}
bool Building::observeEvent(const std::string& venue, int attendance, const std::string& status,
                            double received) {
  if (!matches(venue) || attendance < 0 || !std::isfinite(received) ||
      (event_time_ && received < *event_time_)) { return false; }
  // Empty status is accepted for the lecturer's CLI examples.
  const bool active = status.empty() || status == "ACTIVE";
  if (!active && status != "SCHEDULED" && status != "POSTPONED" &&
      status != "SUSPENDED" && status != "CANCELLED") { return false; }
  event_time_ = received;
  event_addition_ = active && !fire_active_ && !evacuation_pending_ &&
    !state_->evacuating() && attendance >= settings_.event_min_attendance ?
    static_cast<int>(std::lround(attendance * settings_.event_fraction)) : 0;
  return true;
}
void Building::resetCounters(int count) {
  for (auto& sensor : counters_) { sensor->setSimulatedCount(count); }
}
bool Building::setCount(const std::string& building, int count, double now, std::string& reason) {
  if (!matches(building)) { reason = "unknown building"; return false; }
  if (count < 0 || count > capacity()) { reason = "count outside [0, capacity]"; return false; }
  if (!std::isfinite(now)) { reason = "invalid time"; return false; }
  if (fire_active_ || evacuation_pending_ || state_->evacuating()) {
    reason = "injection disabled during fire/evacuation"; return false;
  }
  if (lockdown_ && count > count_) { reason = "entry restricted during lockdown"; return false; }
  resetCounters(count);
  event_addition_ = 0;
  applyState(fusedCount());
  reason = "count set";
  return true;
}
void Building::tick(double now) {
  if (!eventFresh(now)) { event_addition_ = 0; }
  // Widen before addition to avoid overflow with large attendance values.
  const auto total = static_cast<long long>(fusedCount()) + event_addition_;
  applyState(static_cast<int>(std::min<long long>(capacity(), total)));
}
bool Building::full(int count) const { return count >= settings_.full_fraction * capacity(); }
int Building::allowedCount(int desired) const {
  if (fire_active_) { return 0; }
  const int bounded = std::clamp(desired, 0, capacity());
  return lockdown_ ? std::min(count_, bounded) : bounded;
}
void Building::transition(std::unique_ptr<OccupancyState> next) { pending_state_ = std::move(next); }
void Building::applyState(int counted) {
  state_->update(*this, counted);
  // Commit only after the current state's virtual call has returned.
  if (pending_state_) { state_ = std::move(pending_state_); }
}
bool Building::startEvacuation() {
  if (!evacuation_pending_) { return false; }
  evacuation_pending_ = false;
  event_addition_ = 0;
  resetCounters(count_);
  transition(std::make_unique<EvacuatingState>());
  return true;
}
void EmptyState::update(Building& b, int counted) {
  if (b.startEvacuation()) { return; }
  b.count_ = b.allowedCount(counted);
  if (b.full(b.count_)) { b.transition(std::make_unique<FullState>()); }
  else if (b.count_ > 0) { b.transition(std::make_unique<PartialState>()); }
}
void PartialState::update(Building& b, int counted) {
  if (b.startEvacuation()) { return; }
  b.count_ = b.allowedCount(counted);
  if (b.count_ == 0) { b.transition(std::make_unique<EmptyState>()); }
  else if (b.full(b.count_)) { b.transition(std::make_unique<FullState>()); }
}
void FullState::update(Building& b, int counted) {
  if (b.startEvacuation()) { return; }
  b.count_ = b.allowedCount(counted);
  if (b.count_ == 0) { b.transition(std::make_unique<EmptyState>()); }
  else if (!b.full(b.count_)) { b.transition(std::make_unique<PartialState>()); }
}
void EvacuatingState::update(Building& b, int /*counted*/) {
  b.evacuation_pending_ = false;
  b.count_ = std::max(0, b.count_ - b.settings_.evacuation_per_tick);
  b.resetCounters(b.count_);
  b.event_addition_ = 0;
  if (b.count_ == 0) { b.transition(std::make_unique<EmptyState>()); }
}
}  // namespace occupancy_node
