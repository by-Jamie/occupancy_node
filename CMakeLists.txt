cmake_minimum_required(VERSION 3.8...3.13)
project(occupancy_node)

if(NOT CMAKE_CXX_STANDARD)
  set(CMAKE_CXX_STANDARD 17)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
endif()
if(CMAKE_COMPILER_IS_GNUCXX OR CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

find_package(ament_cmake REQUIRED)
find_package(rclcpp REQUIRED)
find_package(builtin_interfaces REQUIRED)
find_package(smart_city_interfaces REQUIRED)
find_package(smart_city_common REQUIRED)

# Domain classes (no ROS dependency) - unit-testable on their own.
add_library(${PROJECT_NAME}_domain STATIC
  src/occupancy_counter.cpp
  src/building.cpp
  src/occupancy_state.cpp
)
set_target_properties(${PROJECT_NAME}_domain PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(${PROJECT_NAME}_domain PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)

# ROS 2 node executable
add_executable(occupancy_manager
  src/main.cpp
  src/occupancy_manager.cpp
)
# ament_target_dependencies() was removed in ROS 2 Lyrical; link CMake targets directly
# (works on Humble, Jazzy, Kilted and Lyrical).
target_link_libraries(occupancy_manager
  ${PROJECT_NAME}_domain
  smart_city_common::smart_city_common
  rclcpp::rclcpp
  ${builtin_interfaces_TARGETS}
  ${smart_city_interfaces_TARGETS})

install(TARGETS occupancy_manager DESTINATION lib/${PROJECT_NAME})
install(DIRECTORY launch config DESTINATION share/${PROJECT_NAME})

if(BUILD_TESTING)
  find_package(ament_cmake_gtest REQUIRED)
  ament_add_gtest(test_domain test/test_domain.cpp)
  target_link_libraries(test_domain ${PROJECT_NAME}_domain)
endif()

ament_package()
