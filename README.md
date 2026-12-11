# Building Occupancy Manager

**Student 13 · Group D — Buildings and Facilities**  
**Package:** `occupancy_node` · **Executable:** `occupancy_manager`  
**Target:** C++17, ROS 2 Lyrical Luth, Ubuntu 26.04, colcon/ament_cmake

This package implements the individual Student 13 specification and applicable Part A requirements. It manages one simulated building and publishes occupancy to the rest of the Smart City platform. It is not a real access-control or life-safety system.

## 1. Verification status and prerequisites

**Verified here:** standalone domain library and seven unit-test groups compile with GCC 14.2 under C++17 and `-Wall -Wextra -Wpedantic -Werror`; all groups pass normally and with undefined-behaviour sanitization. See [`docs/domain-test-results.txt`](docs/domain-test-results.txt).

**Not verified here:** ROS 2 compilation, generated interface compatibility, launch execution, live latency/rate, dashboard registration, other student nodes and system scenarios. This environment runs Debian 13 without ROS 2/colcon. The uploaded `occupancy_node.zip` contained only the original starter package; shared packages and the full workspace were not present. The ROS adapter follows the supplied starter's actual helper API and the specification's baseline message fields, but requires verification in the lecturer workspace. The proposed `SetCount` contract requires approval and generation in `smart_city_interfaces`. No Git branch, PR, review or repository link has been created; those must be completed in the real shared repository.

Before building, follow [`../integration/README.md`](../integration/README.md) to merge the interface, YAML and group launch action. Do not create duplicate shared packages.

## 2. Build and launch

From the real colcon workspace root, with the completed package in its source tree:

```bash
source /opt/ros/lyrical/setup.bash
# If dependencies have not yet been installed:
rosdep install --from-paths src --ignore-src --rosdistro lyrical -r -y
colcon build --packages-up-to occupancy_node --event-handlers console_direct+
source install/setup.bash
```

Adjust `src` in the rosdep command to the actual workspace layout. For the first interface change rebuild all dependent packages before running the integrated system.

Standalone with the lecturer's development registry stub:

```bash
ros2 launch occupancy_node occupancy_manager.launch.py
```

Without any registry or upstream nodes (non-blocking registration retries, degraded heartbeat):

```bash
ros2 launch occupancy_node occupancy_manager.launch.py with_registry:=false
```

For group and full-system operation after merging the shared overlay:

```bash
ros2 launch smart_city_bringup buildings.launch.py
ros2 launch smart_city_bringup master.launch.py
```

Run either group or master, not both concurrently. Use the dashboard **or** the registry stub, never both. The standalone launch uses its package-local config; the group launch uses the identical copy in `smart_city_bringup/config`.

## 3. ROS interfaces

| Direction | Name | Type (smart_city_interfaces) | Behaviour |
|---|---|---|---|
| Publish | `/buildings/occupancy` | `msg/Occupancy` | 1 Hz; building_id, occupant_count, capacity, state, lockdown, stamp |
| Publish | `/system/heartbeat` | `msg/Heartbeat` | 1 Hz via lecturer helper; Student 13, OK or DEGRADED |
| Subscribe | `/security/status` | `msg/SecurityStatus` | Relevant severity ≥ threshold sets lockdown; fresh lower severity clears |
| Subscribe | `/fire/status` | `msg/FireStatus` | Relevant active alarm starts evacuation; clear allows recovery after evacuation |
| Subscribe | `/events/current` | `msg/EventInfo` | Relevant large active event raises count; cancelled/stale removes estimate |
| Server | `/occupancy/get_status` | `srv/GetStatus` | Node name, healthy, last_update, per-building state/count, freshness, registration |
| Server | `/occupancy/set_count` | `srv/SetCount` | Inject exact simulated count; validates building, bounds, fire and lockdown |
| Client | `/system/register` | `srv/RegisterNode` | Non-blocking registration via `SystemServices` |

Default topic QoS is reliable, keep-last 10, volatile. The shared helper owns heartbeat/registration QoS, registration retry and client details. State labels are the uppercase values specified in A9. The executor is single-threaded; callbacks do not wait or sleep. The primary state is computed/published from a wall timer; a separate wall timer emits heartbeat. A service mutates the domain immediately, and the next normal publication reflects it (no extra publications that disturb the 1 Hz stream). Status reports the most recently applied domain count/state; sensor callback effects become visible by the next update. `last_update` is refreshed by updates and successful injections.

## 4. Architecture and pattern justification

![Class diagram](docs/class-diagram.svg)

- `OccupancyCounter`: abstract sensor interface with `count`, `confidence` and a simulation-only setter. `DoorCounter`, `BadgeReader`, `WifiCounter` store independent readings and confidence calibrations. `Building` owns them in `vector<unique_ptr<OccupancyCounter>>` and fuses them through virtual calls. The simulated sensor sources are deliberately deterministic: no hardware, random generator or extra ROS interface is required. The initial readings differ; injection synchronizes them to a known ground truth. Fusion rounds the confidence-weighted mean to the nearest integer, so 300/290/315 at 0.5/0.3/0.2 yields 300.
- `Building`: plain C++ State context; holds configuration by value, count, event contribution, safety flags and last relevant input times. It owns the current state via `unique_ptr<OccupancyState>`. No type switch or `dynamic_cast` selects the state. `Settings` is a validated construction-time value object (not shared mutable domain state); the building and sensor data are private.
- `OccupancyState`: pure virtual `update(Building&, int)` and `name()`, with four concrete states. Each decides its own outgoing transitions. Normal states admit bounded estimated counts; `EvacuatingState` ignores entry estimates and decrements the current count. State changes are requested by the current state and committed after its virtual method returns, avoiding destruction of the executing object. The virtual `evacuating()` query allows guards without switching on state labels.
- `OccupancyManager`: thin ROS adapter implementing `SmartCityComponent` and `SystemNode` exactly as the starter does. Composition delegates registration and heartbeat to `smart_city::SystemServices`, rather than reimplementing lecturer infrastructure. It translates messages and requests to domain methods, and domain output to the existing shared messages.
- **Observer:** the three ROS subscriptions are the mandatory Observer pattern described in Part B §7. ROS publishers are subjects; the node is notified asynchronously through callback observers. Fire, security and event callbacks change distinct domain inputs. No separate in-process Observer is required by the individual specification. This keeps upstream implementations loosely coupled.

### State semantics

![State diagram](docs/state-diagram.svg)

Normal counts: EMPTY at zero, FULL at or above `full_fraction × capacity` (default 1350), PARTIAL otherwise. A new matching fire alarm requests EVACUATING on the next 1 Hz tick, even if a clear arrives before that tick. Entry counts are ignored during evacuation. Each subsequent update removes up to `evacuation_per_tick` people; with 1200 injected and 100/tick, count reaches zero 12 ticks after entering EVACUATING. EMPTY is then reported; if the fire alarm remains active, count stays zero. A fresh explicit clear is required before count injection or event-based entry resumes. A clear received mid-evacuation does not abort it. Lockdown is an independent flag, not a fifth state, and never prevents exits or evacuation.

## 5. Parameters and engineering assumptions

| Parameter | Default | Meaning |
|---|---:|---|
| `student_id` | 13 | Must be 13 |
| `publish_rate_hz` | 1.0 | Must be 1.0 (specification); heartbeat also fixed 1 Hz |
| `building_id` | Engineering | Canonical published ID |
| `location_aliases` | [Building A] | Exact case-sensitive aliases for fire, security, venue and service requests |
| `capacity` | 1500 | Maximum admitted occupancy; permits Scenario 4's 1200 |
| `full_fraction` | 0.9 | Full threshold in (0,1] |
| `evacuation_per_tick` | 100 | Positive people per 1-second update |
| `lockdown_severity` | 7 | Inclusive threshold, valid range 1–10 |
| `event_min_attendance` | 100 | Inclusive minimum for a large event |
| `event_fraction` | 0.5 | Share of attendance estimated inside building, in (0,1] |
| `stale_after_s` | 3.0 | Maximum age; configurable shorter, never longer than 3 s |
| `future_tolerance_s` | 0.1 | Tolerated clock skew, [0,1] seconds |
| `door_count`, `badge_count`, `wifi_count` | 300, 290, 315 | Independent initial simulated readings, [0, capacity] |
| `door_confidence`, `badge_confidence`, `wifi_confidence` | 0.5, 0.3, 0.2 | Positive confidence weights, each ≤ 1 |

All parameters are startup-only and declared read-only. Change YAML and restart to apply. Bad types, invalid bounds or invalid configuration cause a clear fatal error and nonzero exit; the model never silently operates with an invalid capacity/rate.

**Assumptions made where Part B leaves details open:**

1. One building meets FR-13.1. Engineering and Building A are treated as aliases for the same simulated building so both lecturer scenarios target it. In a real deployment coordinate the canonical ID and aliases with Students 14–18. Venue matching is exact; unrelated events/alarms are ignored, including City Centre unless configured as an alias. Multiple buildings/floors are optional stretch goals, excluded.
2. The count is a simulation, not hardware. The baseline is stable until injection; a large event contributes a rounded fraction of its attendance, capped at capacity. Repeated announcements replace the previous contribution rather than accumulating. ACTIVE (and an empty status for the lecturer's minimal CLI example) contributes; SCHEDULED, POSTPONED, SUSPENDED, CANCELLED do not. Unknown statuses are rejected. Only the latest relevant event is modeled. A set-count injection resets the baseline and current event contribution; later fresh event messages may change the estimate.
3. Lockdown prevents count increases and rejects upward injections, while allowing decreases. A fresh matching severity below the threshold clears it. `lockdown_recommended` and intrusion flags do not override the explicit severity rule. A current event estimate may become admissible after lockdown clears. Count injection is disallowed during fire or evacuation. Fire takes priority over all counts and stale safety alarms remain latched, rather than automatically clearing a safety incident.
4. The node accepts zero message stamps as unstamped CLI/test messages and uses monotonic receipt time. Nonzero stamps are compared to ROS time; stale/far-future messages are ignored. Monotonic time ages accepted data, and older relevant observations are ignored. Startup defaults: no alarm, no lockdown, no event. A stale event contribution expires to zero; stale fire/security retain their last safety flags until a fresh clear. Health is DEGRADED when any relevant input is missing/stale; all three relevant inputs must be fresh for OK. Unrelated locations do not refresh this building's health. This is intentionally conservative and may mean DEGRADED on an otherwise operational city if upstream nodes never publish matching neutral messages. Discuss periodic neutral messages/IDs with the group. Registration status is separately reported; absence of dashboard does not stop operation.
5. The specification provides no concrete `SetCount.srv` fields; the proposed contract is documented in the integration directory and requires approval. The existing message fields are assumed to match A9. Service latency and 1 Hz rates are measured by the live checker, not guaranteed under arbitrary CPU/network load.

## 6. Tests

Run ROS-independent tests (requires only a C++17 compiler):

```bash
cd /path/to/occupancy_node
g++ -std=c++17 -Wall -Wextra -Wpedantic -Werror -Iinclude \
  src/domain.cpp test/test_domain.cpp -o /tmp/occupancy_tests
/tmp/occupancy_tests
```

Run the same automated tests through the ROS build system from the workspace root:

```bash
colcon test --packages-select occupancy_node --event-handlers console_direct+
colcon test-result --verbose
```

Run the full runtime checker in two terminals, with the same unused ROS domain ID, no other upstream publishers and a fresh default configuration:

```bash
# Terminal 1
source /opt/ros/lyrical/setup.bash
source install/setup.bash
export ROS_DOMAIN_ID=73
ros2 launch occupancy_node occupancy_manager.launch.py
```

```bash
# Terminal 2, from workspace root; replace path with actual package path
source /opt/ros/lyrical/setup.bash
source install/setup.bash
export ROS_DOMAIN_ID=73
set -o pipefail
python3 src/occupancy_node/test/runtime_check.py | tee occupancy-runtime.log
```

The runtime checker verifies startup defaults, registration, 1 Hz occupancy/heartbeat (0.8–1.2 Hz tolerance for scheduling), T1–T5, bad injections, evacuation monotonicity, stale safety latch, clearing and event expiry. It exits nonzero on failure. Restart the node before repeating. The test is supplied but has not been run in this environment.

For the lecturer demonstration and manual scenario commands, see [`docs/test-report.md`](docs/test-report.md). For requirement-by-requirement implementation evidence see [`docs/compliance.md`](docs/compliance.md).
