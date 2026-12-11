# Test report and runtime demonstration

## Evidence available now

Environment: Debian 13, GCC 14.2.0; ROS 2 and colcon unavailable. `domain-test-results.txt` is the actual terminal output from two builds. First build: C++17, strict warnings with `-Werror`. Second build: same flags plus `-fsanitize=undefined -fno-sanitize-recover=all`. Both execute all seven test groups, no warnings or sanitizer diagnostics. Python files were parsed with `ast`, YAML loaded with PyYAML, and `package.xml` parsed as XML; these are syntax checks, not ROS build/run evidence. The overlay helper was also exercised on a synthetic representative CMake tree: dry run, apply and idempotent reapply succeeded (see `overlay-test-results.txt`). This does not verify the real shared CMake file. Both SVG diagrams were generated and visually inspected.

| Spec test | Domain test / actual result | Live ROS test / status |
|---|---|---|
| T1: count 0 | PASS, EMPTY | Pending: set_count(0), occupancy EMPTY |
| T2: ≥90% | PASS, 1349 PARTIAL, 1350 FULL | Pending: default capacity 1500, inject 1350 |
| T3: fire | PASS, EVACUATING first tick; 1200 to 0; late stale latch; early clear | Pending: measure alarm→EVACUATING <2 s, observe decrease to zero |
| T4: severity 8 | PASS, lockdown true; 7 boundary; reject entry, allow exit | Pending: publish Building A severity 8, measure output |
| T5: status <2 s | Not a domain test (ROS service transport) | Pending: runtime checker measures wall-clock service round trip |

Additional actual domain results: confidence fusion, saturation of huge event attendance, no cumulative event increments, stale expiry at >3 s, cancelled event, invalid configuration/count/status/severity, wrong locations, out-of-order security data, missing/stale health, fire priority during lockdown and recovery. No claims are made about the ROS adapter's successful compilation or real-time scheduling.

## Manual standalone procedure

Start the standalone launch in one terminal and source the same workspace in all other terminals. In a fresh unused ROS domain run:

```bash
ros2 node list
ros2 topic list
ros2 service list
ros2 topic echo /buildings/occupancy
# Other terminal:
ros2 topic hz /buildings/occupancy
ros2 topic hz /system/heartbeat
ros2 service call /occupancy/get_status smart_city_interfaces/srv/GetStatus '{}'
```

Expected: PARTIAL count 300 capacity 1500 building Engineering, 1 Hz on each topic, DEGRADED with no upstream feeds, registry stub accepted when enabled. Use `rqt_graph` to inspect subscriptions. Verify message stamps, Student 13 and registered=yes status. Restart before each independent test if safety flags remain set.

### T1/T2 and state demonstration

```bash
ros2 service call /occupancy/set_count smart_city_interfaces/srv/SetCount "{building_id: 'Engineering', count: 0}"
ros2 service call /occupancy/set_count smart_city_interfaces/srv/SetCount "{building_id: 'Engineering', count: 300}"
ros2 service call /occupancy/set_count smart_city_interfaces/srv/SetCount "{building_id: 'Engineering', count: 1350}"
ros2 service call /occupancy/set_count smart_city_interfaces/srv/SetCount "{building_id: 'Engineering', count: 500}"
```

Observe each output for at least one tick before the next command: EMPTY → PARTIAL → FULL → PARTIAL. Invalid count -1, 1501 and unknown building should return success=false without altering count.

### T3 and scenario 4: building fire

```bash
ros2 service call /occupancy/set_count smart_city_interfaces/srv/SetCount "{building_id: 'Engineering', count: 1200}"
# Observe 1200 first, then:
ros2 topic pub --once /fire/status smart_city_interfaces/msg/FireStatus "{alarm_active: true, zone: 'Engineering', smoke_index: 95.0}"
```

Expected: EVACUATING within two seconds of alarm receipt; approximately 12 more one-second ticks to zero; state EMPTY, no rebound despite the one-shot alarm becoming stale. Record actual latency using the Python checker. Try injection of 1300 during evacuation and verify rejection. Send clear after reaching zero:

```bash
ros2 topic pub --once /fire/status smart_city_interfaces/msg/FireStatus "{alarm_active: false, zone: 'Engineering'}"
ros2 service call /occupancy/set_count smart_city_interfaces/srv/SetCount "{building_id: 'Engineering', count: 300}"
```

### T4 and scenario 5: security

```bash
ros2 topic pub --once /security/status smart_city_interfaces/msg/SecurityStatus "{location: 'Building A', severity: 8, intrusion_detected: true, lockdown_recommended: true}"
ros2 service call /occupancy/set_count smart_city_interfaces/srv/SetCount "{building_id: 'Engineering', count: 500}"
```

Expected: lockdown=true within next output; increasing injection rejected, decreases accepted. Wait >3 seconds: status security stale, flag remains set. Clear with severity 0:

```bash
ros2 topic pub --once /security/status smart_city_interfaces/msg/SecurityStatus "{location: 'Building A', severity: 0}"
```

### Event and normal scenario

With no alarm/lockdown and baseline 300, run a continuous publisher for more than 3 seconds, then stop it (Ctrl+C):

```bash
ros2 topic pub -r 1 /events/current smart_city_interfaces/msg/EventInfo "{venue: 'Engineering', event_name: 'Open day', attendance: 400, status: 'ACTIVE'}"
```

Expected: 500 while fresh, 300 after >3 s plus at most one update period. Repeat for an unrelated venue; no change. Test healthy status by running three matching neutral publishers in separate terminals:

```bash
ros2 topic pub -r 1 /fire/status smart_city_interfaces/msg/FireStatus "{zone: 'Engineering', alarm_active: false}"
ros2 topic pub -r 1 /security/status smart_city_interfaces/msg/SecurityStatus "{location: 'Engineering', severity: 0}"
ros2 topic pub -r 1 /events/current smart_city_interfaces/msg/EventInfo "{venue: 'Engineering', attendance: 0, status: 'CANCELLED'}"
```

Expected: healthy=true and heartbeat OK. Stop any feed: status DEGRADED after >3 s. For stale-stamp test, send a nonzero ancient timestamp (e.g. stamp `{sec: 1, nanosec: 0}` in wall-clock mode) with severity 8 when unlocked; expect no lockdown. Zero stamp uses receipt time, as required for lecturer CLI examples.

### T5: latency

The runtime checker times every service request from `call_async` through completion and fails if ≥2.0 s. Run after discovery in an isolated domain. A manual `time ros2 service call ...` includes CLI startup/discovery, so it is only a supplementary rough check, not the authoritative T5 measurement.

## Group / master integration (pending)

Use the actual shared workspace, real lighting/HVAC and dashboard nodes, and only one publisher for each owning topic except controlled scenario injection. Confirm:

| Scenario | Student 13 checks | Expected downstream checks (not implemented by Student 13) |
|---|---|---|
| 1 Normal | Valid count, state and periodic heartbeat; registration appears in dashboard; matching neutral inputs keep OK | Lighting/HVAC consume occupancy; dashboard overall >80 as group criterion |
| 4 Fire / evacuation | Inject 1200 using service, then matching fire; EVACUATING within 2 s, falls to 0 | Lighting/HVAC, fire/emergency dispatcher react per their own specifications |
| 5 Security | Matching severity 8 sets lockdown; exit remains permitted | Security/emergency/dashboard propagate incident |
| Final assessment | Remain operational through weather, grid and event cascade; respond to relevant fire/security at final incident | Full dashboard/rqt_graph, all participants' reactions |

Check `/buildings/lighting_status`, `/buildings/hvac_status`, `/system/heartbeat`, `/system/alive` and `rqt_graph`. Change occupancy 0→300→1350 and verify lighting/HVAC behaviour against their own actual specifications (not provided). If scenario publishers inject directly on `/buildings/occupancy`, ensure consumers can process those samples; prefer `/occupancy/set_count` for Scenario 4 to avoid competing publishers. Student 13 does not subscribe to its own output. Other scenarios are group tests but no additional Student 13 input is required. Use lecturer scenario controller commands as given in A11 and coordinate actual scenario argument names with the lecturer package.

Capture the real test output and screenshots after these checks; do not treat this procedure as evidence of live success. Record actual ROS distribution, commit hash, measured rates, T3/T5 latencies, dashboard registration, group/master launch and failures in the final submission. No Git link or peer review was available here.
