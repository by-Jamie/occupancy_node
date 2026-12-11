# Requirements traceability

Source: `Student_13_Building_Occupancy_Manager_-_Smart_City_Specification.docx`, Part A and Part B, especially §§2–13. Template: uploaded `occupancy_node.zip`. “Implemented” refers to code present, not proof of a successful ROS build. Domain evidence is from actual GCC tests; runtime claims remain pending.

| Requirement | Implementation / evidence | Verification |
|---|---|---|
| FR-13.1 weighted sensor fusion | `OccupancyCounter`, `DoorCounter`, `BadgeReader`, `WifiCounter`, `Building::fusedCount` | Domain PASS |
| FR-13.2 four State classes, full ≥90% | `OccupancyState`, `EmptyState`, `PartialState`, `FullState`, `EvacuatingState`; threshold parameter; no state switch in context | Domain PASS T1/T2 |
| FR-13.3 fire | `onFire`, `observeFire`, state transition, `EvacuatingState::update`; fresh matching alarm, decrement to 0 | Domain PASS; timing pending |
| FR-13.4 security | `onSecurity`, `observeSecurity`, `allowedCount`; severity ≥7, lockdown flag | Domain PASS T4; ROS pending |
| FR-13.5 large event | `onEvent`, `observeEvent`, `tick`; fresh venue-matched attendance contributes without double counting | Domain PASS; ROS pending |
| FR-13.6 injection (Scenario 4) | `SetCount.srv` overlay; `onSetCount`, `Building::setCount`; count 1200 supported | Domain PASS; contract approval and service build pending |
| FR-13.7 occupancy at 1 Hz | `publishData`, wall timer, shared Occupancy fields and stamp | Implemented; live rate pending |
| Part B §4 three subscriptions | Exact names `/security/status`, `/fire/status`, `/events/current`; Observer callbacks affect domain | Domain PASS; ROS pending |
| Part B §5 GetStatus | `/occupancy/get_status`, node state/count, health, last_update and registration | Implemented; T5 live latency pending |
| Part B §§6–7 OOP / State + Observer | Two abstract hierarchies, 3 counters + 4 states, virtual dispatch, unique_ptr container, private domain state; three ROS subscriptions | Domain compiled and tested; diagrams included |
| Part A A5 Lyrical/C++17 | CMake C++17 required, strict warning flags, `target_link_libraries`, const shared subscription pointers; wall timers, nonblocking callbacks | Domain warning-free; Lyrical build pending |
| A5 launch and parameterization | Standalone launch retained; group reference and YAML overlay; validated startup parameters | Syntax checked; real group/master pending |
| A5 default/stale/QoS | Defaults 300 and no alarm/lockdown/event; 3s age; event fallback, safety latch, degraded status, reliable depth 10 | Domain PASS; ROS stamp and QoS pending |
| A6 abstraction/encapsulation/inheritance/polymorphism | Domain classes independent of ROS; private mutable runtime data, validated Settings value object | Domain PASS |
| A7 Observer and State documented | README, class/state diagram sources + SVGs | Present |
| A8 common interfaces | `OccupancyManager` inherits `rclcpp::Node`, `SmartCityComponent`, `SystemNode`; uses starter `SystemServices` for registration + heartbeat | Template API matched; ROS pending |
| A9 shared interface compatibility | Baseline message fields; only new SetCount primitive service; no existing message changes | Actual shared definitions unavailable; verify before integration |
| A10 hierarchical launch | Reference Group D action, shared YAML and integration instructions | Actual bringup absent; merge/test pending |
| A11/B11 integration | Runtime checker and manual scenarios 1, 4, 5 plus final assessment procedure | Pending live/full workspace |
| A12/A13 deliverables | Source, CMake, XML, launch, config, README, UML, test report and actual domain logs | Provided; Git and live evidence pending |
| Part B §8 demo lighting/HVAC | Occupancy output and downstream inspection steps in test report | Other student packages absent; pending |
| Part B §9 T1–T5 | Automated C++ and runtime checks; T1–T4 domain PASS, T5 transport test supplied | ROS T1–T5 pending |
| Part B §14 stretch goals | One building, no per-floor estimation | Optional, not included |

## Changes relative to the uploaded starter

- Replaced `ExampleSource` header/source and its example test with `domain.hpp`, `domain.cpp`, and `test_domain.cpp`. Removed the starter-only `TEMPLATE_GUIDE.md` and replaced README.
- Replaced the placeholder `TemplateNode` weather subscriber and Float64 publisher with `OccupancyManager`, three required input topics, Occupancy output, both services and domain model. Retained the lecturer's registration/heartbeat helper pattern and common interfaces.
- Updated `main.cpp` for the real node and fatal startup error handling; updated CMake and package dependencies, enabled CTest domain test, retained standalone launch and registry-stub option.
- Replaced placeholder YAML with occupancy-specific configuration. Added runtime test, diagrams and documentation.
- Proposed shared changes, not applied to actual lecturer repository: add `smart_city_interfaces/srv/SetCount.srv` and one generator entry, replace/add Student 13 bringup YAML, verify/merge only occupancy action in `buildings.launch.py`. No changes to common classes, other messages/services, scenario publishers, master launch or other nodes. The overlay helper is dry-run by default.

## Open items before final assessment

Obtain the original full workspace and approved SetCount schema, compile/test in Ubuntu 26.04 with ROS 2 Lyrical, resolve any actual interface mismatch, perform the runtime checker and group/master scenarios, collect logs/screenshots and complete Git PR/review process. These are prerequisites for claiming full compliance. No external repository or live system was supplied, so none of these are claimed completed.
