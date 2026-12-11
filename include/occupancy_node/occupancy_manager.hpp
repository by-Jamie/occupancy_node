#pragma once

#include <memory>
#include <optional>
#include <string>
#include <chrono>

#include "rclcpp/rclcpp.hpp"
#include "builtin_interfaces/msg/time.hpp"
#include "smart_city_common/smart_city_component.hpp"
#include "smart_city_common/system_node.hpp"
#include "smart_city_common/system_services.hpp"
#include "smart_city_interfaces/msg/occupancy.hpp"
#include "smart_city_interfaces/msg/security_status.hpp"
#include "smart_city_interfaces/msg/fire_status.hpp"
#include "smart_city_interfaces/msg/event_info.hpp"
#include "smart_city_interfaces/srv/get_status.hpp"
#include "smart_city_interfaces/srv/set_count.hpp"
#include "occupancy_node/domain.hpp"

namespace occupancy_node {
class OccupancyManager final : public rclcpp::Node,
  public smart_city::SmartCityComponent, public smart_city::SystemNode {
public:
  explicit OccupancyManager(const rclcpp::NodeOptions& options = rclcpp::NodeOptions());
  void initialize() override;
  void update() override;
  void publishData() override;
  void registerNode() override;
  void publishHealth() override;
private:
  using Occupancy = smart_city_interfaces::msg::Occupancy;
  using Security = smart_city_interfaces::msg::SecurityStatus;
  using Fire = smart_city_interfaces::msg::FireStatus;
  using Event = smart_city_interfaces::msg::EventInfo;
  using GetStatus = smart_city_interfaces::srv::GetStatus;
  using SetCount = smart_city_interfaces::srv::SetCount;
  void onSecurity(const Security::ConstSharedPtr msg);
  void onFire(const Fire::ConstSharedPtr msg);
  void onEvent(const Event::ConstSharedPtr msg);
  void onStatus(const std::shared_ptr<GetStatus::Request>, std::shared_ptr<GetStatus::Response>);
  void onSetCount(const std::shared_ptr<SetCount::Request>, std::shared_ptr<SetCount::Response>);
  double monotonicNow() const;
  std::optional<double> receivedTime(const builtin_interfaces::msg::Time& stamp);
  Settings readSettings();
  bool healthy() const;
  std::unique_ptr<Building> building_;
  double stale_after_s_{3.0};
  double publish_rate_hz_{1.0};
  double future_tolerance_s_{0.1};
  int student_id_{13};
  std::chrono::steady_clock::time_point started_{std::chrono::steady_clock::now()};
  rclcpp::Time last_update_{0, 0, RCL_ROS_TIME};
  rclcpp::Publisher<Occupancy>::SharedPtr occupancy_pub_;
  rclcpp::Subscription<Security>::SharedPtr security_sub_;
  rclcpp::Subscription<Fire>::SharedPtr fire_sub_;
  rclcpp::Subscription<Event>::SharedPtr event_sub_;
  rclcpp::Service<GetStatus>::SharedPtr status_srv_;
  rclcpp::Service<SetCount>::SharedPtr count_srv_;
  rclcpp::TimerBase::SharedPtr update_timer_, heartbeat_timer_;
  std::unique_ptr<smart_city::SystemServices> system_;
};
}  // namespace occupancy_node
