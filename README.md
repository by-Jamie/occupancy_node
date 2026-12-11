# Student 13 - Building Occupancy Manager

C++17 and ROS 2 implementation of the Building Occupancy Manager for the ELS4 Smart City assignment.

## Overview

The node estimates building occupancy using confidence-weighted sensor fusion, manages occupancy states using the State design pattern and responds to security, fire and event information through the Observer design pattern.

## Repository Branches

- `main` – Developed and revised implementation.
- `ai-implementation` – Independently generated AI implementation, retained for comparison.

## Requirements

- ROS 2 Lyrical
- C++17
- Smart City shared packages and interfaces
- Additional `SetCount.srv` interface

## Build and Run

From the Smart City workspace:

```bash
colcon build --packages-up-to occupancy_node
source install/setup.bash
ros2 launch occupancy_node occupancy_manager.launch.py
```

## Testing

```bash
colcon test --packages-select occupancy_node
colcon test-result --verbose
```

## Documentation

The accompanying assignment report contains the architectural rationale, UML diagrams, testing evidence and critical comparison of both implementations.

## Author

Jamie O’Connor – ELS4, 2026