#include <memory>

#include "rclcpp/rclcpp.hpp"
#include "occupancy_node/occupancy_manager.hpp"

int main(int argc, char ** argv)
{
  rclcpp::init(argc, argv);
  rclcpp::spin(std::make_shared<occupancy_node::OccupancyManager>());
  rclcpp::shutdown();
  return 0;
}
