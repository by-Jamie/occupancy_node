#include <exception>
#include <memory>
#include "rclcpp/rclcpp.hpp"
#include "occupancy_node/occupancy_manager.hpp"

int main(int argc, char** argv) {
  rclcpp::init(argc, argv);
  try {
    rclcpp::spin(std::make_shared<occupancy_node::OccupancyManager>());
  } catch (const std::exception& error) {
    RCLCPP_FATAL(rclcpp::get_logger("occupancy_manager"), "%s", error.what());
    rclcpp::shutdown();
    return 1;
  }
  rclcpp::shutdown();
  return 0;
}
