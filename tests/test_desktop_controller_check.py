import sys
import unittest
from unittest.mock import Mock, patch
from types import SimpleNamespace
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "benchmarks" / "desktop"))
from controller_check import DesktopCheck, run_desktop


class ControllerCheckTests(unittest.TestCase):
    def setUp(self):
        self.check = DesktopCheck()

    def exercise(self, instance):
        self.check.button(instance, 0)
        self.check.axis(instance, 0, 0.8)

    def connect_two(self):
        self.check.added(10, [0.0, -1.0])
        self.check.added(20, [0.0, -1.0])

    def test_two_inputs_need_separate_evidence(self):
        self.connect_two()
        self.exercise(10)
        self.assertFalse(self.check.summary()["passed"])
        self.exercise(20)
        report = self.check.summary()
        self.assertTrue(report["passed"])
        self.assertFalse(report["game_input_verified"])
        self.assertFalse(report["same_physical_device_verified"])

    def test_drift_and_unrecognized_id(self):
        self.connect_two()
        self.check.button(10, 0)
        self.check.axis(10, 0, 0.2)
        self.check.axis(10, 0, float("nan"))
        self.exercise(999)
        self.exercise(20)
        self.assertFalse(self.check.summary()["passed"])

    def test_duplicate_add_preserves_evidence(self):
        self.connect_two()
        self.exercise(10)
        self.check.added(10, [0.8, -1.0])
        self.exercise(20)
        self.assertTrue(self.check.summary()["passed"])

    def test_disconnect_clears_old_evidence_and_return_needs_new_input(self):
        self.connect_two()
        self.exercise(10)
        self.exercise(20)
        self.assertFalse(self.check.summary(True)["passed"])
        self.check.removed(10)
        self.assertFalse(self.check.summary()["passed"])
        self.exercise(10)  # Stale disconnected event must not count.
        self.check.added(30, [0.0])
        self.assertFalse(self.check.summary(True)["passed"])
        self.exercise(30)
        self.assertTrue(self.check.summary(True)["passed"])
        self.assertEqual(self.check.summary()["max_simultaneous"], 2)

    def test_three_devices_do_not_claim_two_controller_result(self):
        self.connect_two()
        self.exercise(10)
        self.exercise(20)
        self.check.added(30, [0.0])
        self.assertFalse(self.check.summary()["passed"])

    def test_sequential_single_devices_do_not_pass(self):
        self.check.added(10, [0.0])
        self.exercise(10)
        self.check.removed(10)
        self.check.added(20, [0.0])
        self.exercise(20)
        self.assertFalse(self.check.summary()["passed"])


class DesktopAdapterTests(unittest.TestCase):
    def test_mock_events_and_cleanup(self):
        # No SDL, graphics, connected hardware, or device files used in CI.
        pygame = SimpleNamespace(
            version=SimpleNamespace(vernum=(2, 6, 0)),
            display=Mock(), joystick=Mock(), event=Mock(), time=Mock(),
            error=RuntimeError, QUIT=1, JOYDEVICEADDED=2, JOYDEVICEREMOVED=3,
            JOYBUTTONDOWN=4, JOYAXISMOTION=5,
        )
        def joystick(index):
            return SimpleNamespace(get_instance_id=lambda: (10, 20, 30)[index],
                                   get_numaxes=lambda: 1, get_axis=lambda _: 0.0)
        pygame.joystick.get_count.return_value = 2
        pygame.joystick.Joystick.side_effect = joystick
        event = SimpleNamespace
        pygame.event.get.side_effect = [[
            event(type=4, instance_id=10, button=1),
            event(type=5, instance_id=10, axis=0, value=0.8),
            event(type=4, instance_id=20, button=1),
            event(type=5, instance_id=20, axis=0, value=0.8),
            event(type=3, instance_id=10),
            event(type=2, device_index=2),
            event(type=4, instance_id=30, button=1),
            event(type=5, instance_id=30, axis=0, value=0.8),
        ]]
        with patch.dict(sys.modules, {"pygame": pygame}), \
             patch("controller_check.time.monotonic", side_effect=[0, 0, 6]):
            report = run_desktop(5, True)
        self.assertTrue(report["passed"])
        self.assertFalse(report["same_physical_device_verified"])
        pygame.joystick.quit.assert_called_once()
        pygame.display.quit.assert_called_once()



if __name__ == "__main__":
    unittest.main()
