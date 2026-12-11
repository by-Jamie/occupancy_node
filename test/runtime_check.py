#!/usr/bin/env python3
"""Run against a fresh standalone node with default YAML, in an isolated ROS domain."""
import sys
import time

import rclpy
from rclpy.node import Node
from smart_city_interfaces.msg import Occupancy, FireStatus, SecurityStatus, EventInfo, Heartbeat
from smart_city_interfaces.srv import GetStatus, SetCount


class RuntimeCheck(Node):
    def __init__(self):
        super().__init__('occupancy_runtime_check')
        self.occ = None
        self.occ_times = []
        self.hb_times = []
        self.create_subscription(Occupancy, '/buildings/occupancy', self.on_occupancy, 10)
        self.create_subscription(Heartbeat, '/system/heartbeat', self.on_heartbeat, 10)
        self.fire = self.create_publisher(FireStatus, '/fire/status', 10)
        self.security = self.create_publisher(SecurityStatus, '/security/status', 10)
        self.events = self.create_publisher(EventInfo, '/events/current', 10)
        self.status = self.create_client(GetStatus, '/occupancy/get_status')
        self.count = self.create_client(SetCount, '/occupancy/set_count')

    def on_occupancy(self, msg):
        if msg.building_id == 'Engineering':
            self.occ = msg
            self.occ_times.append(time.monotonic())

    def on_heartbeat(self, msg):
        if msg.node_name == 'occupancy_manager' and msg.student_id == 13:
            self.hb_times.append(time.monotonic())

    def wait(self, predicate, timeout, description):
        end = time.monotonic() + timeout
        while not predicate():
            if time.monotonic() >= end:
                raise RuntimeError(f'Timeout: {description}')
            rclpy.spin_once(self, timeout_sec=0.05)

    def spin_for(self, seconds):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            rclpy.spin_once(self, timeout_sec=0.05)

    def call(self, client, request):
        start = time.monotonic()
        future = client.call_async(request)
        self.wait(future.done, 2.0, 'service response (T5)')
        elapsed = time.monotonic() - start
        if elapsed >= 2.0:
            raise RuntimeError(f'T5 service took {elapsed:.3f}s')
        return future.result(), elapsed

    def inject(self, count, expected=True, building='Engineering'):
        response, elapsed = self.call(self.count, SetCount.Request(building_id=building, count=count))
        if response.success != expected:
            raise RuntimeError(f'Unexpected set_count response: {response}')
        print(f'set_count {count}: success={response.success} ({elapsed:.3f}s)', flush=True)

    def expect(self, count, state):
        self.wait(lambda: self.occ is not None and self.occ.occupant_count == count
                  and self.occ.state == state, 2.0, f'{state} count={count}')

    def run(self):
        self.wait(lambda: self.status.service_is_ready() and self.count.service_is_ready()
                  and all(p.get_subscription_count() for p in (self.fire, self.security, self.events))
                  and self.occ is not None, 15, 'ROS discovery')
        self.expect(300, 'PARTIAL')
        status, elapsed = self.call(self.status, GetStatus.Request())
        if status.healthy or 'state=PARTIAL' not in status.status_text:
            raise RuntimeError(f'Expected degraded startup with valid occupancy: {status}')
        print(f'PASS startup without upstream feeds, status {elapsed:.3f}s', flush=True)
        self.wait(lambda: len(self.occ_times) >= 5 and len(self.hb_times) >= 5, 8, 'periodic topics')
        for name, times in [('occupancy', self.occ_times), ('heartbeat', self.hb_times)]:
            hz = (len(times) - 1) / (times[-1] - times[0])
            if not 0.8 <= hz <= 1.2:
                raise RuntimeError(f'{name} rate {hz:.2f} Hz outside test tolerance')
            print(f'PASS {name} rate: {hz:.2f} Hz', flush=True)
        status, _ = self.call(self.status, GetStatus.Request())
        if 'registered=yes' not in status.status_text:
            raise RuntimeError('Registration not confirmed; run with_registry:=true')
        print('PASS registration with registry stub', flush=True)
        self.inject(0)
        self.expect(0, 'EMPTY')
        print('PASS T1', flush=True)
        self.inject(1350)
        self.expect(1350, 'FULL')
        print('PASS T2', flush=True)
        self.inject(-1, False)
        self.inject(1501, False)
        self.inject(10, False, 'Other')
        self.inject(1200)
        self.expect(1200, 'PARTIAL')
        start = time.monotonic()
        self.fire.publish(FireStatus(alarm_active=True, zone='Engineering'))
        self.wait(lambda: self.occ.state == 'EVACUATING', 2.0, 'T3 fire transition')
        latency = time.monotonic() - start
        self.inject(1300, False)
        previous = self.occ.occupant_count
        end = time.monotonic() + 16
        while self.occ.state != 'EMPTY' or self.occ.occupant_count != 0:
            if time.monotonic() >= end:
                raise RuntimeError('T3 evacuation did not reach zero')
            rclpy.spin_once(self, timeout_sec=0.1)
            if self.occ.occupant_count > previous:
                raise RuntimeError('Occupancy increased during evacuation')
            previous = self.occ.occupant_count
        self.spin_for(1.2)
        self.expect(0, 'EMPTY')
        print(f'PASS T3 fire latency {latency:.3f}s and evacuation to zero', flush=True)
        self.fire.publish(FireStatus(alarm_active=False, zone='Engineering'))
        self.spin_for(0.5)
        self.inject(300)
        self.expect(300, 'PARTIAL')
        self.security.publish(SecurityStatus(location='Building A', severity=8))
        self.wait(lambda: self.occ.lockdown, 2.0, 'T4 lockdown')
        self.inject(400, False)
        self.spin_for(3.2)
        if not self.occ.lockdown:
            raise RuntimeError('Stale security must not clear lockdown')
        self.security.publish(SecurityStatus(location='Building A', severity=0))
        self.wait(lambda: not self.occ.lockdown, 2.0, 'lockdown clear')
        print('PASS T4 lockdown, stale latch and clear', flush=True)
        self.events.publish(EventInfo(venue='Engineering', attendance=400, status='ACTIVE'))
        self.expect(500, 'PARTIAL')
        self.expect_event_expiry()
        # Refresh all three feeds, then verify healthy status response.
        self.fire.publish(FireStatus(alarm_active=False, zone='Engineering'))
        self.security.publish(SecurityStatus(location='Engineering', severity=0))
        self.events.publish(EventInfo(venue='Engineering', attendance=0, status='CANCELLED'))
        self.spin_for(0.5)
        status, elapsed = self.call(self.status, GetStatus.Request())
        if not status.healthy or 'count=300' not in status.status_text:
            raise RuntimeError(f'Unexpected healthy status: {status}')
        print(f'PASS T5 status {elapsed:.3f}s; all runtime checks passed', flush=True)

    def expect_event_expiry(self):
        self.wait(lambda: self.occ.occupant_count == 300, 5.0, 'event stale fallback')
        print('PASS event addition and expiry', flush=True)


def main():
    rclpy.init()
    node = RuntimeCheck()
    try:
        node.run()
        return 0
    except Exception as exc:
        print(f'FAIL: {exc}', file=sys.stderr)
        return 1
    finally:
        node.destroy_node()
        rclpy.shutdown()


if __name__ == '__main__':
    sys.exit(main())
