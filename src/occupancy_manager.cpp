#include "occupancy_node/occupancy_manager.hpp"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <utility>

#include "smart_city_interfaces/msg/heartbeat.hpp"
#include "smart_city_common/topics.hpp"


using namespace std::chrono_literals;
using std::placeholders::_1;
using std::placeholders::_2;


namespace occupancy_node{
  // Topic names and local event helpers
  namespace{
    constexpr char kOccupancyTopic[]  = "/buildings/occupancy";
    constexpr char kSecurityTopic[]   = "/security/status";
    constexpr char kFireTopic[]       = "/fire/status";
    constexpr char kEventTopic[]      = "/events/current";
    constexpr char kStatusService[]   = "/occupancy/get_status";
    constexpr char kCountService[]    = "/occupancy/set_count";

    bool eventActive(const smart_city_interfaces::msg::EventInfo & event){
      return event.status == "ACTIVE" || (event.status.empty() && event.attendance > 0);
    }

    std::string eventKey(const smart_city_interfaces::msg::EventInfo & event){
      return event.venue + "\n" + event.event_name;
    }
  }


  /* Node setup */
  OccupancyManager::OccupancyManager(const rclcpp::NodeOptions & options): rclcpp::Node("occupancy_manager", options){
    initialize();
    registerNode();
  }


  int OccupancyManager::integerParameter(const std::string & name, int fallback, int low, int high){
    const auto value = declare_parameter<std::int64_t>(name, fallback);
    if (value < low || value > high) {
      throw std::invalid_argument("invalid parameter: " + name);
    }
    return static_cast<int>(value);
  }



  void OccupancyManager::initialize(){
    loadParameters();
    initializeCounters();
    configureParameterCallback();
    initializeCommunication();
    initializeTimers();

    RCLCPP_INFO(get_logger(), "%s initialised (student %d, %.1f Hz, building %s)",
      get_name(), student_id_, publish_rate_hz_, building_->id().c_str());
  }



  void OccupancyManager::loadParameters(){
    const int max_int             = std::numeric_limits<int>::max();
    student_id_                   = integerParameter("student_id", 13, 13, 13);
    publish_rate_hz_              = declare_parameter<double>("publish_rate_hz", 1.0);
    const auto id                 = declare_parameter<std::string>("building_id", "Engineering");
    aliases_                      = declare_parameter<std::vector<std::string>>("building_aliases", {"Building A"});
    const int capacity            = integerParameter("capacity", 1500, 1, max_int);
    const double full_fraction    = declare_parameter<double>("full_fraction", 0.9);
    const double evacuation_rate  = declare_parameter<double>("evacuation_rate_per_s", 100.0);
    reference_count_              = integerParameter("initial_count", 100, 0, capacity);

    lockdown_severity_      = integerParameter("lockdown_severity", 7, 0, 10);
    event_min_attendance_   = integerParameter("event_min_attendance", 100, 1, max_int);
    event_fraction_         = declare_parameter<double>("event_attendance_fraction", 1.0);


    if (!std::isfinite(publish_rate_hz_) ||
        publish_rate_hz_ < 1.0 ||
        publish_rate_hz_ > 100.0 ||
        !std::isfinite(event_fraction_) ||
        event_fraction_ <= 0.0 ||
        event_fraction_ > 1.0){
      throw std::invalid_argument("invalid publish rate or event attendance fraction");
    }

    building_ = std::make_unique<Building>(id, capacity, full_fraction, evacuation_rate);
  }



  void OccupancyManager::initializeCounters(){
    const int capacity  = building_->capacity();
    const int max_int   = std::numeric_limits<int>::max();

    const double door_conf  = declare_parameter<double>("door_confidence", 0.9);
    const double badge_conf = declare_parameter<double>("badge_confidence", 0.8);
    const double wifi_conf  = declare_parameter<double>("wifi_confidence", 0.6);
    const int door_bias     = integerParameter("door_bias", 0, -capacity, capacity);
    const int badge_bias    = integerParameter("badge_bias", -6, -capacity, capacity);
    const int wifi_bias     = integerParameter("wifi_bias", 8, -capacity, capacity);
    const int devices       = integerParameter("wifi_devices_per_person", 2, 1, max_int);

    counters_.add(std::make_unique<DoorCounter>(door_conf, door_bias));
    counters_.add(std::make_unique<BadgeReader>(badge_conf, badge_bias));
    counters_.add(std::make_unique<WifiCounter>(wifi_conf, wifi_bias, devices));
  }



  void OccupancyManager::configureParameterCallback(){
    // Model parameters are loaded at startup, not partially applied during a run.
    const std::vector<std::string> model_params = {
      "student_id", "publish_rate_hz", "building_id", "building_aliases", "capacity",
      "full_fraction", "evacuation_rate_per_s", "initial_count", "lockdown_severity",
      "event_min_attendance", "event_attendance_fraction", "door_confidence",
      "badge_confidence", "wifi_confidence", "door_bias", "badge_bias", "wifi_bias",
      "wifi_devices_per_person"
    };

    param_cb_handle_ = add_on_set_parameters_callback(
      [model_params](const std::vector<rclcpp::Parameter> & parameters) {
        rcl_interfaces::msg::SetParametersResult result;
        result.successful = true;
        for (const auto & p : parameters) {
          for (const auto & name : model_params) {
            if (p.get_name() == name) {
              result.successful = false;
              result.reason = name + " is a startup parameter; edit YAML and restart";
              return result;
            }
          }
        }
        return result;
      });
  }



  void OccupancyManager::initializeCommunication(){
    occupancy_pub_ = create_publisher<Occupancy>(kOccupancyTopic, smart_city::DEFAULT_QOS_DEPTH);

    security_sub_ = create_subscription<SecurityStatus>(kSecurityTopic, smart_city::DEFAULT_QOS_DEPTH,
      std::bind(&OccupancyManager::onSecurity, this, _1));

    fire_sub_ = create_subscription<FireStatus>(kFireTopic, smart_city::DEFAULT_QOS_DEPTH,
      std::bind(&OccupancyManager::onFire, this, _1));

    event_sub_ = create_subscription<EventInfo>(kEventTopic, smart_city::DEFAULT_QOS_DEPTH,
      std::bind(&OccupancyManager::onEvent, this, _1));

    status_srv_ = create_service<GetStatus>(kStatusService,
      std::bind(&OccupancyManager::onGetStatus, this, _1, _2));

    count_srv_ = create_service<SetCount>(kCountService,
      std::bind(&OccupancyManager::onSetCount, this, _1, _2));
  }



  void OccupancyManager::initializeTimers(){
    building_->update(counters_.estimate(reference_count_), 0.0);
    last_update_ = now();

    const auto period = std::chrono::duration<double>(1.0 / publish_rate_hz_);
    update_timer_ = create_wall_timer(std::chrono::duration_cast<std::chrono::nanoseconds>(period),
      [this]() { update(); });
    heartbeat_timer_ = create_wall_timer(1s, [this]() { publishHealth(); });
  }



  /* Incoming data validation and health */
  bool OccupancyManager::fresh(const Seen & seen) const{
    if (!seen) {
      return false;
    }
    const double age = (now() - *seen).seconds();
    return age >= 0.0 && age <= smart_city::STALE_AFTER_S;
  }



  bool OccupancyManager::record(const builtin_interfaces::msg::Time & stamp, Seen & destination){
    const auto received = now();
    if (stamp.sec < 0 || stamp.nanosec >= 1000000000U) {
      return false;
    }

    const rclcpp::Time source(stamp, received.get_clock_type());
    rclcpp::Time effective = received;

    // Unstamped CLI messages use their arrival time.
    if (source.nanoseconds() != 0) {
      if (source > received || (received - source).seconds() > smart_city::STALE_AFTER_S) {
        return false;
      }
      effective = source;
    }

    // Reject out-of-order messages.
    if (destination && effective < *destination && *destination <= received) {
      return false;
    }
    destination = effective;
    return true;
  }



  bool OccupancyManager::healthy() const{
    return fresh(security_seen_) && fresh(fire_seen_) && fresh(event_seen_);
  }



  bool OccupancyManager::matches(const std::string & location) const{
    if (location == building_->id()) {
      return true;
    }

    for (const auto & alias : aliases_) {
      if (location == alias) {
        return true;
      }
    }

    return false;
  }



  /* Subscriber callbacks - Observer pattern */
  void OccupancyManager::onSecurity(const SecurityStatus::ConstSharedPtr msg){
    if (!record(msg->stamp, security_seen_) || !matches(msg->location)) {
      return;
    }
    // Only an explicit fresh matching lower-severity report clears a lockdown.
    building_->setLockdown(static_cast<int>(msg->severity) >= lockdown_severity_);
  }



  void OccupancyManager::onFire(const FireStatus::ConstSharedPtr msg){
    if (!record(msg->stamp, fire_seen_) || !matches(msg->zone)) {
      return;
    }
    building_->setFireAlarm(msg->alarm_active);
    if (msg->alarm_active && !building_->isEvacuating()) {
      // Enter the emergency state immediately without waiting for the next timer.
      building_->update(building_->count(), 0.0);
      reference_count_ = 0;
      exact_count_ = true;
      suppressEvent();
    }
  }



  void OccupancyManager::onEvent(const EventInfo::ConstSharedPtr msg){
    if (!record(msg->stamp, event_seen_) || !matches(msg->venue)) {
      return;
    }

    managed_event_seen_ = event_seen_;

    // Clear suppression when the event ends or a different event arrives
    if (!eventActive(*msg) || (suppressed_event_ && *suppressed_event_ != eventKey(*msg))) {
      suppressed_event_.reset();
    }
    managed_event_ = *msg;
    if (building_->isEvacuating()) {
      suppressEvent();
    }
  }



  /* Event occupancy */
  // Prevent an active event from refilling the building after evacuation or injection.
  void OccupancyManager::suppressEvent(){
    if (managed_event_ && eventActive(*managed_event_)) {
      suppressed_event_ = eventKey(*managed_event_);
    }
  }


  int OccupancyManager::eventContribution() const{
    if (!fresh(managed_event_seen_) || !managed_event_ || !eventActive(*managed_event_)) {
      return 0;
    }

    if (suppressed_event_ && *suppressed_event_ == eventKey(*managed_event_)){
      return 0;
    }

    const auto attendance = managed_event_->attendance;
    if (static_cast<std::int64_t>(attendance) < event_min_attendance_){
      return 0;
    }

    const double contribution = std::round(attendance * event_fraction_);
    if (contribution > building_->capacity()) {
      return building_->capacity();
    }

    return static_cast<int>(contribution);
  }



  /* Periodic update and publishing */
  void OccupancyManager::update(){
    if (building_->isEvacuating() || building_->fireAlarm()) {
      reference_count_ = 0;
      exact_count_ = true;
      suppressEvent();
    }
    // Event attendance is an absolute contribution, not added repeatedly each tick.
    const std::int64_t total = static_cast<std::int64_t>(reference_count_) + eventContribution();
    int target = building_->capacity();
    if (total < target) {
      target = static_cast<int>(total);
    }
    const int estimated_count = counters_.estimate(target, exact_count_);
    const double seconds = 1.0 / publish_rate_hz_;

    building_->update(estimated_count, seconds);
    last_update_ = now();
    publishData();
  }



  void OccupancyManager::publishData(){
    Occupancy msg;
    msg.stamp = now();
    msg.building_id = building_->id();
    msg.occupant_count = building_->count();
    msg.capacity = building_->capacity();
    msg.state = building_->stateName();
    msg.lockdown = building_->lockdown();
    occupancy_pub_->publish(msg);
  }


  /* Dashboard registration and heartbeat */
  void OccupancyManager::registerNode(){
    smart_city::NodeDescription description;
    description.node_name = get_name();
    description.student_id = student_id_;
    description.published_topics = {kOccupancyTopic};
    description.subscribed_topics = {kSecurityTopic, kFireTopic, kEventTopic};
    system_ = std::make_unique<smart_city::SystemServices>(this, std::move(description));
    system_->startRegistration();
  }


  void OccupancyManager::publishHealth(){
    using smart_city_interfaces::msg::Heartbeat;
    if (system_) {
      system_->publishHeartbeat(healthy() ? Heartbeat::STATUS_OK : Heartbeat::STATUS_DEGRADED);
    }
  }


  /* Service callbacks */
  void OccupancyManager::onGetStatus(const std::shared_ptr<GetStatus::Request> /*request*/,
    std::shared_ptr<GetStatus::Response> response){
    std::ostringstream text;
    text << "building="     << building_->id() << ", count=" << building_->count()
         << ", capacity="   << building_->capacity() << ", state=" << building_->stateName()
         << ", lockdown="   << (building_->lockdown() ? "true" : "false")
         << ", fire_alarm=" << (building_->fireAlarm() ? "true" : "false")
         << ", security="   << (fresh(security_seen_) ? "fresh" : "stale/none")
         << ", fire="       << (fresh(fire_seen_) ? "fresh" : "stale/none")
         << ", events="     << (fresh(event_seen_) ? "fresh" : "stale/none")
         << ", registered=" << (system_ && system_->isRegistered() ? "yes" : "no");

    response->node_name = get_name();
    response->healthy = healthy();
    response->status_text = text.str();
    response->last_update = last_update_;
  }

  

  void OccupancyManager::onSetCount(const std::shared_ptr<SetCount::Request> request,
    std::shared_ptr<SetCount::Response> response){
    response->success = false;
    if (!matches(request->building_id)) {
      response->message = "unknown building";
      return;
    }

    if (request->occupant_count < 0 || request->occupant_count > building_->capacity()) {
      response->message = "count must be within building capacity";
      return;
    }

    if (building_->isEvacuating() || building_->fireAlarm()) {
      response->message = "count injection disabled during evacuation";
      return;
    }

    if (building_->lockdown() && request->occupant_count > building_->count()) {
      response->message = "entry restricted during lockdown";
      return;
    }

    reference_count_ = request->occupant_count;
    exact_count_ = true;
    suppressEvent();
    building_->update(counters_.estimate(reference_count_, true), 0.0);
    last_update_ = now();
    response->success = true;
    response->message = "occupancy set to " + std::to_string(building_->count());
  }
}  // namespace occupancy_node
