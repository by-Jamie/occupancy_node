#include "occupancy_node/occupancy_manager.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <utility>
#include "rcl_interfaces/msg/parameter_descriptor.hpp"
#include "smart_city_interfaces/msg/heartbeat.hpp"

namespace occupancy_node {
namespace {
using namespace std::chrono_literals;
constexpr char kOccupancy[] = "/buildings/occupancy";
constexpr char kSecurity[] = "/security/status";
constexpr char kFire[] = "/fire/status";
constexpr char kEvents[] = "/events/current";
constexpr char kStatus[] = "/occupancy/get_status";
constexpr char kSetCount[] = "/occupancy/set_count";
int checkedInt(std::int64_t value) {
  if (value < std::numeric_limits<int>::min() || value > std::numeric_limits<int>::max()) {
    throw std::invalid_argument("integer parameter outside supported range");
  }
  return static_cast<int>(value);
}
}  // namespace

OccupancyManager::OccupancyManager(const rclcpp::NodeOptions& options)
: rclcpp::Node("occupancy_manager", options) {
  initialize();
  registerNode();
}

Settings OccupancyManager::readSettings() {
  Settings s;
  rcl_interfaces::msg::ParameterDescriptor descriptor;
  descriptor.read_only = true;
  descriptor.description = "Startup configuration; restart to change";
  const auto integer = [&](const std::string& name, int fallback) {
    return checkedInt(declare_parameter<std::int64_t>(name, fallback, descriptor));
  };
  const auto real = [&](const std::string& name, double fallback) {
    return declare_parameter<double>(name, fallback, descriptor);
  };
  student_id_ = integer("student_id", 13);
  publish_rate_hz_ = real("publish_rate_hz", 1.0);
  if (student_id_ != 13 || publish_rate_hz_ != 1.0) {
    throw std::invalid_argument("student_id must be 13 and publish_rate_hz must be 1.0");
  }
  s.building_id = declare_parameter<std::string>("building_id", s.building_id, descriptor);
  s.location_aliases = declare_parameter<std::vector<std::string>>(
    "location_aliases", s.location_aliases, descriptor);
  s.capacity = integer("capacity", s.capacity);
  s.full_fraction = real("full_fraction", s.full_fraction);
  s.evacuation_per_tick = integer("evacuation_per_tick", s.evacuation_per_tick);
  s.lockdown_severity = integer("lockdown_severity", s.lockdown_severity);
  s.event_min_attendance = integer("event_min_attendance", s.event_min_attendance);
  s.event_fraction = real("event_fraction", s.event_fraction);
  s.stale_after_s = real("stale_after_s", s.stale_after_s);
  future_tolerance_s_ = real("future_tolerance_s", 0.1);
  if (!std::isfinite(future_tolerance_s_) || future_tolerance_s_ < 0 || future_tolerance_s_ > 1.0) {
    throw std::invalid_argument("future_tolerance_s must be in [0, 1]");
  }
  s.door_count = integer("door_count", s.door_count);
  s.badge_count = integer("badge_count", s.badge_count);
  s.wifi_count = integer("wifi_count", s.wifi_count);
  s.door_confidence = real("door_confidence", s.door_confidence);
  s.badge_confidence = real("badge_confidence", s.badge_confidence);
  s.wifi_confidence = real("wifi_confidence", s.wifi_confidence);
  s.validate();
  return s;
}

void OccupancyManager::initialize() {
  if (building_) { return; }
  auto settings = readSettings();
  stale_after_s_ = settings.stale_after_s;
  building_ = std::make_unique<Building>(std::move(settings));
  const auto qos = rclcpp::QoS(rclcpp::KeepLast(10)).reliable();
  occupancy_pub_ = create_publisher<Occupancy>(kOccupancy, qos);
  security_sub_ = create_subscription<Security>(kSecurity, qos,
    [this](const Security::ConstSharedPtr msg) { onSecurity(msg); });
  fire_sub_ = create_subscription<Fire>(kFire, qos,
    [this](const Fire::ConstSharedPtr msg) { onFire(msg); });
  event_sub_ = create_subscription<Event>(kEvents, qos,
    [this](const Event::ConstSharedPtr msg) { onEvent(msg); });
  status_srv_ = create_service<GetStatus>(kStatus,
    [this](const std::shared_ptr<GetStatus::Request> req,
           std::shared_ptr<GetStatus::Response> res) { onStatus(req, res); });
  count_srv_ = create_service<SetCount>(kSetCount,
    [this](const std::shared_ptr<SetCount::Request> req,
           std::shared_ptr<SetCount::Response> res) { onSetCount(req, res); });
  last_update_ = now();
  const auto period = std::chrono::duration_cast<std::chrono::nanoseconds>(
    std::chrono::duration<double>(1.0 / publish_rate_hz_));
  update_timer_ = create_wall_timer(period, [this] { update(); });
  heartbeat_timer_ = create_wall_timer(1s, [this] { publishHealth(); });
  RCLCPP_INFO(get_logger(), "Managing %s (capacity %d)", building_->id().c_str(), building_->capacity());
}

void OccupancyManager::registerNode() {
  if (system_) { return; }
  smart_city::NodeDescription description;
  description.node_name = get_name();
  description.student_id = student_id_;
  description.published_topics = {kOccupancy};
  description.subscribed_topics = {kSecurity, kFire, kEvents};
  system_ = std::make_unique<smart_city::SystemServices>(this, std::move(description));
  system_->startRegistration();
}

double OccupancyManager::monotonicNow() const {
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - started_).count();
}
std::optional<double> OccupancyManager::receivedTime(const builtin_interfaces::msg::Time& stamp) {
  const double receipt = monotonicNow();
  if (stamp.sec == 0 && stamp.nanosec == 0) { return receipt; }
  if (stamp.sec < 0 || stamp.nanosec >= 1000000000U) { return std::nullopt; }
  const double age = (now() - rclcpp::Time(stamp, get_clock()->get_clock_type())).seconds();
  // Allow configured clock skew; reject clearly future/stale messages.
  if (age < -future_tolerance_s_ || age > stale_after_s_) { return std::nullopt; }
  return receipt - std::max(0.0, age);
}
void OccupancyManager::onSecurity(const Security::ConstSharedPtr msg) {
  const auto received = receivedTime(msg->stamp);
  const auto severity = static_cast<std::int64_t>(msg->severity);
  if (received && severity >= 0 && severity <= 10) {
    building_->observeSecurity(msg->location, static_cast<int>(severity), *received);
  }
}
void OccupancyManager::onFire(const Fire::ConstSharedPtr msg) {
  const auto received = receivedTime(msg->stamp);
  if (received) { building_->observeFire(msg->zone, msg->alarm_active, *received); }
}
void OccupancyManager::onEvent(const Event::ConstSharedPtr msg) {
  const auto received = receivedTime(msg->stamp);
  const auto attendance = static_cast<std::int64_t>(msg->attendance);
  if (received && attendance >= 0 && attendance <= std::numeric_limits<int>::max()) {
    building_->observeEvent(msg->venue, static_cast<int>(attendance), msg->status, *received);
  }
}
void OccupancyManager::update() {
  const auto before = building_->state();
  building_->tick(monotonicNow());
  last_update_ = now();
  if (before != building_->state()) {
    RCLCPP_INFO(get_logger(), "%s -> %s (count %d)", before.c_str(), building_->state().c_str(), building_->count());
  }
  publishData();
}
void OccupancyManager::publishData() {
  Occupancy msg;
  msg.stamp = now();
  msg.building_id = building_->id();
  msg.occupant_count = building_->count();
  msg.capacity = building_->capacity();
  msg.state = building_->state();
  msg.lockdown = building_->lockdown();
  occupancy_pub_->publish(msg);
}
bool OccupancyManager::healthy() const { return building_->healthy(monotonicNow()); }
void OccupancyManager::publishHealth() {
  using smart_city_interfaces::msg::Heartbeat;
  if (system_) { system_->publishHeartbeat(healthy() ? Heartbeat::STATUS_OK : Heartbeat::STATUS_DEGRADED); }
}
void OccupancyManager::onStatus(const std::shared_ptr<GetStatus::Request>,
                                std::shared_ptr<GetStatus::Response> response) {
  const double t = monotonicNow();
  const auto freshness = [](bool fresh) { return fresh ? "fresh" : "stale/none"; };
  std::ostringstream text;
  text << "building=" << building_->id() << " count=" << building_->count()
       << " capacity=" << building_->capacity() << " state=" << building_->state()
       << " lockdown=" << (building_->lockdown() ? "true" : "false")
       << " fire_active=" << (building_->fireActive() ? "true" : "false")
       << " fire=" << freshness(building_->fireFresh(t))
       << " security=" << freshness(building_->securityFresh(t))
       << " events=" << freshness(building_->eventFresh(t))
       << " registered=" << (system_ && system_->isRegistered() ? "yes" : "no");
  response->node_name = get_name();
  response->healthy = building_->healthy(t);
  response->status_text = text.str();
  response->last_update = last_update_;
}
void OccupancyManager::onSetCount(const std::shared_ptr<SetCount::Request> request,
                                  std::shared_ptr<SetCount::Response> response) {
  response->success = building_->setCount(request->building_id, request->count,
    monotonicNow(), response->message);
  if (response->success) { last_update_ = now(); }
}
}  // namespace occupancy_node
