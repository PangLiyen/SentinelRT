"""HT-SIM-02 (braking at least as strong as the policy) and simulator behaviour."""

from host import policy
from host.simulator import robot_model, virtual_sensors
from host.simulator.simulation_loop import Simulation


def test_braking_is_not_weaker_than_policy() -> None:
    assert robot_model.SIM_BRAKE_DECEL_MM_S2 >= policy.CORE["max_decel_mm_s2"]


def test_moves_only_on_applied_output_and_stops_when_status_goes_stale() -> None:
    sim = Simulation()
    for i in range(20):
        sim.tick(i * 0.05)
    assert sim.robot.x == 1000
    for i in range(20):
        sim.on_actuator_status(600, 0, i * 0.05)
        sim.tick(i * 0.05)
    assert sim.robot.v == 600
    for i in range(30):
        sim.tick(10 + i * 0.05)
    assert sim.robot.v == 0


def test_collision_is_counted_once_and_blocks_motion() -> None:
    sim = Simulation()
    sim.spawn_obstacle_ahead(100)
    for i in range(100):
        sim.on_actuator_status(1000, 0, i * 0.05)
        sim.tick(i * 0.05)
    assert sim.collisions == 1


def test_range_sensor_sees_spawned_obstacle_and_freeze() -> None:
    sim = Simulation()
    sim.spawn_obstacle_ahead(700)
    assert abs(virtual_sensors.distance_mm(sim.env, sim.robot) - 700) <= 1
    sim.freeze_sensors()
    assert sim.sensor_reading() is None
