#include "occupancy_node/domain.hpp"
#include <functional>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>
using namespace occupancy_node;

namespace {
void require(bool condition, const char* message) {
  if (!condition) { throw std::runtime_error(message); }
}
void inject(Building& b, int count) {
  std::string reason;
  require(b.setCount(b.id(), count, 0, reason), "valid injection rejected");
}
void fusion() {
  Settings s; s.door_count = 100; s.badge_count = 200; s.wifi_count = 300;
  Building b(s);
  require(b.fusedCount() == 170 && b.count() == 170, "weighted fusion incorrect");
  DoorCounter door(20, 0.5); BadgeReader badge(30, 0.3); WifiCounter wifi(40, 0.2);
  require(door.count() == 20 && badge.count() == 30 && wifi.count() == 40, "sensor readings");
}
void normalStates() {
  Building b(Settings{});
  require(b.count() == 300 && b.state() == "PARTIAL", "default partial");
  inject(b, 0); require(b.state() == "EMPTY", "T1 empty");
  inject(b, 1349); require(b.state() == "PARTIAL", "below threshold");
  inject(b, 1350); require(b.state() == "FULL", "T2 threshold");
  inject(b, 1500); require(b.state() == "FULL", "capacity full");
  inject(b, 100); require(b.state() == "PARTIAL", "full to partial");
  inject(b, 1500); inject(b, 0); require(b.state() == "EMPTY", "full to empty");
  inject(b, 1350); require(b.state() == "FULL", "empty to full");
}
void evacuation() {
  Building b(Settings{}); inject(b, 1200);
  require(!b.observeFire("Other", true, 0), "unrelated fire accepted");
  require(b.observeFire("Engineering", true, 1), "fire rejected");
  b.tick(1); require(b.state() == "EVACUATING" && b.count() == 1200, "T3 transition");
  std::string reason;
  require(!b.setCount(b.id(), 1400, 1, reason), "entry accepted during fire");
  b.observeEvent(b.id(), 1000, "ACTIVE", 1);
  for (int i = 1; i <= 12; ++i) {
    b.tick(i + 1);
    require(b.count() == 1200 - i * 100, "evacuation rate or clamping");
  }
  require(b.state() == "EMPTY" && b.fireActive() && !b.fireFresh(13), "stale fire must stay latched");
  b.tick(14); require(b.count() == 0, "rebound after evacuation");
  b.observeFire(b.id(), false, 15); inject(b, 50);
  require(b.state() == "PARTIAL", "recovery after explicit clear");
}
void earlyClear() {
  Building b(Settings{}); inject(b, 150);
  b.observeFire(b.id(), true, 1); b.observeFire(b.id(), false, 1.5);
  b.tick(2); require(b.state() == "EVACUATING", "short fire pulse lost");
  b.tick(3); b.tick(4); require(b.count() == 0 && b.state() == "EMPTY", "early clear must finish");
  b.observeFire(b.id(), true, 5); b.tick(5);
  require(b.state() == "EVACUATING", "empty fire enters state");
  b.tick(6); require(b.state() == "EMPTY", "empty fire returns empty");
}
void lockdown() {
  Building b(Settings{}); inject(b, 300);
  require(!b.observeSecurity("Elsewhere", 8, 1), "wrong location");
  require(b.observeSecurity("Building A", 8, 1) && b.lockdown(), "T4 lockdown");
  b.observeEvent(b.id(), 1000, "ACTIVE", 1); b.tick(1);
  require(b.count() == 300, "lockdown allowed entry");
  std::string reason;
  require(!b.setCount(b.id(), 400, 2, reason), "lockdown accepted injection increase");
  require(b.setCount(b.id(), 200, 2, reason), "lockdown blocked exit");
  b.tick(5); require(b.lockdown() && !b.securityFresh(5), "stale lockdown cleared");
  require(!b.observeSecurity(b.id(), 0, 0), "out-of-order security accepted");
  b.observeSecurity(b.id(), 6, 6); require(!b.lockdown(), "clear below threshold");
  b.observeSecurity(b.id(), 7, 7); require(b.lockdown(), "threshold 7");
  b.observeFire(b.id(), true, 7); b.tick(7); b.tick(8);
  require(b.count() == 100 && b.lockdown(), "fire must override entry restriction for exits");
}
void events() {
  Building b(Settings{});
  require(!b.observeEvent("Other", 400, "ACTIVE", 0), "wrong venue");
  b.observeEvent(b.id(), 99, "ACTIVE", 0); b.tick(0); require(b.count() == 300, "small event");
  b.observeEvent(b.id(), 400, "ACTIVE", 1); b.tick(1); require(b.count() == 500, "event addition");
  b.observeEvent(b.id(), 400, "ACTIVE", 2); b.tick(2); require(b.count() == 500, "event accumulation");
  b.tick(5); require(b.count() == 500, "exact freshness boundary");
  b.tick(5.01); require(b.count() == 300, "stale event fallback");
  b.observeEvent(b.id(), std::numeric_limits<int>::max(), "", 6); b.tick(6);
  require(b.count() == 1500 && b.state() == "FULL", "event saturation");
  b.observeEvent(b.id(), 400, "CANCELLED", 7); b.tick(7); require(b.count() == 300, "cancelled event");
}
void validationAndHealth() {
  Building b(Settings{}); std::string reason;
  require(!b.healthy(0), "missing feeds reported healthy");
  require(!b.setCount("Other", 10, 0, reason), "invalid building accepted");
  require(!b.setCount(b.id(), -1, 0, reason), "negative accepted");
  require(!b.setCount(b.id(), 1501, 0, reason), "overcapacity accepted");
  require(!b.observeSecurity(b.id(), 11, 0), "bad severity accepted");
  require(!b.observeEvent(b.id(), -1, "ACTIVE", 0), "negative attendance accepted");
  require(!b.observeEvent(b.id(), 500, "BAD", 0), "unknown event status accepted");
  b.observeFire(b.id(), false, 1); b.observeSecurity(b.id(), 0, 1);
  b.observeEvent(b.id(), 0, "CANCELLED", 1);
  require(b.healthy(4) && !b.healthy(4.01), "health freshness");
  Settings invalid; invalid.capacity = 0;
  bool threw = false; try { Building bad(invalid); } catch (const std::invalid_argument&) { threw = true; }
  require(threw, "invalid capacity not rejected");
  invalid = Settings{}; invalid.door_confidence = 0;
  threw = false; try { Building bad(invalid); } catch (const std::invalid_argument&) { threw = true; }
  require(threw, "invalid confidence not rejected");
}
}  // namespace
int main() {
  const std::vector<std::pair<std::string, std::function<void()>>> tests{
    {"weighted fusion", fusion}, {"T1/T2 normal states", normalStates},
    {"T3 evacuation and stale alarm", evacuation}, {"early clear and empty fire", earlyClear},
    {"T4 lockdown and fire priority", lockdown}, {"event handling", events},
    {"validation and health", validationAndHealth}};
  int failures = 0;
  for (const auto& test : tests) {
    try { test.second(); std::cout << "PASS " << test.first << '\n'; }
    catch (const std::exception& e) { ++failures; std::cerr << "FAIL " << test.first << ": " << e.what() << '\n'; }
  }
  std::cout << tests.size() - failures << '/' << tests.size() << " test groups passed\n";
  return failures == 0 ? 0 : 1;
}
