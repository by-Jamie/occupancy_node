#ifndef OCCUPANCY_NODE__OCCUPANCY_MANAGER_HPP_
#define OCCUPANCY_NODE__OCCUPANCY_MANAGER_HPP_

#include <memory>
#include <optional>
#include <string>
#include <vector>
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
#include "occupancy_node/building.hpp"
#include "occupancy_node/occupancy_counter.hpp"

namespace occupancy_node{
  class OccupancyManager : public rclcpp::Node,public smart_city::SmartCityComponent, public smart_city::SystemNode{
  public:
    explicit OccupancyManager(const rclcpp::NodeOptions & options = rclcpp::NodeOptions());

    // SmartCityComponent interface
    void initialize() override;
    void update() override;
    void publishData() override;

    // SystemNode interface
    void registerNode() override;
    void publishHealth() override;


  private:
    // Initialization helpers
    void loadParameters();
    void initializeCounters();
    void configureParameterCallback();
    void initializeCommunication();
    void initializeTimers();

  
    // Message and service aliases
    using Occupancy       = smart_city_interfaces::msg::Occupancy;
    using SecurityStatus  = smart_city_interfaces::msg::SecurityStatus;
    using FireStatus      = smart_city_interfaces::msg::FireStatus;
    using EventInfo       = smart_city_interfaces::msg::EventInfo;
    using GetStatus       = smart_city_interfaces::srv::GetStatus;
    using SetCount        = smart_city_interfaces::srv::SetCount;

    // Receipt time for unstamped CLI messages, otherwise the older of source and receipt times.
    using Seen = std::optional<rclcpp::Time>;


    // Incoming data validation
    bool record(const builtin_interfaces::msg::Time & stamp, Seen & destination);
    bool fresh(const Seen & seen) const;
    bool healthy() const;
    bool matches(const std::string & location) const;
    int integerParameter(const std::string & name, int fallback, int low, int high);


    // Event occupancy
    int eventContribution() const;
    void suppressEvent();


    // Subscriber callbacks
    void onSecurity(const SecurityStatus::ConstSharedPtr msg);
    void onFire(const FireStatus::ConstSharedPtr msg);
    void onEvent(const EventInfo::ConstSharedPtr msg);


    // Service callbacks
    void onGetStatus(const std::shared_ptr<GetStatus::Request> request,std::shared_ptr<GetStatus::Response> response);
    void onSetCount(const std::shared_ptr<SetCount::Request> request,std::shared_ptr<SetCount::Response> response);


    // Node configuration
    int student_id_{13};
    double publish_rate_hz_{1.0};
    int lockdown_severity_{7};
    int event_min_attendance_{100};
    double event_fraction_{1.0};


    // Occupancy simulation
    int reference_count_{0};
    bool exact_count_{false};
    std::vector<std::string> aliases_;


    // Domain objects
    CounterFusion counters_;
    std::unique_ptr<Building> building_;


    // Incoming message timestamps
    Seen security_seen_;
    Seen fire_seen_;
    Seen event_seen_;
    Seen managed_event_seen_;


    // Event tracking
    std::optional<EventInfo> managed_event_;
    std::optional<std::string> suppressed_event_;

    rclcpp::Time last_update_{0, 0, RCL_ROS_TIME};


    // ROS 2 publisher and subscribers
    rclcpp::Publisher<Occupancy>::SharedPtr occupancy_pub_;
    rclcpp::Subscription<SecurityStatus>::SharedPtr security_sub_;
    rclcpp::Subscription<FireStatus>::SharedPtr fire_sub_;
    rclcpp::Subscription<EventInfo>::SharedPtr event_sub_;

    
    // Service servers
    rclcpp::Service<GetStatus>::SharedPtr status_srv_;
    rclcpp::Service<SetCount>::SharedPtr count_srv_;

    
    // Timers and system services
    rclcpp::TimerBase::SharedPtr update_timer_;
    rclcpp::TimerBase::SharedPtr heartbeat_timer_;
    rclcpp::node_interfaces::OnSetParametersCallbackHandle::SharedPtr param_cb_handle_;
    std::unique_ptr<smart_city::SystemServices> system_;
  };
}  // namespace occupancy_node
#endif
