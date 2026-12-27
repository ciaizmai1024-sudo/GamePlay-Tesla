#!/usr/bin/env python3
"""Read-only two-controller acceptance on an ordinary desktop PC (not a vehicle)."""
import argparse
import json
import math
import os
import time
from dataclasses import dataclass, field

AXIS_DELTA = 0.5


@dataclass
class InputEvidence:
    label: int
    baseline: tuple
    buttons: set = field(default_factory=set)
    axes: set = field(default_factory=set)

    @property
    def complete(self):
        return bool(self.buttons and self.axes)


class DesktopCheck:
    """Track only the current connection, never a persistent hardware identity."""

    def __init__(self):
        self.active = {}
        self.next_label = 1
        self.max_simultaneous = 0
        self.waiting_for_return = False
        self.reconnect_observed = False
        self.return_label = None

    def added(self, instance_id, baseline):
        if instance_id in self.active:
            return
        item = InputEvidence(self.next_label, tuple(baseline))
        self.next_label += 1
        self.active[instance_id] = item
        self.max_simultaneous = max(self.max_simultaneous, len(self.active))
        if self.waiting_for_return and len(self.active) == 2:
            self.reconnect_observed = True
            self.return_label = item.label
            self.waiting_for_return = False

    def removed(self, instance_id):
        if instance_id not in self.active:
            return
        if len(self.active) == 2:
            self.waiting_for_return = True
            self.reconnect_observed = False
            self.return_label = None
        del self.active[instance_id]

    def button(self, instance_id, button):
        if instance_id in self.active and button >= 0:
            self.active[instance_id].buttons.add(button)

    def axis(self, instance_id, axis, value):
        item = self.active.get(instance_id)
        if item is None or not 0 <= axis < len(item.baseline):
            return
        baseline = item.baseline[axis]
        if math.isfinite(value) and -1 <= value <= 1 and math.isfinite(baseline):
            if abs(value - baseline) >= AXIS_DELTA:
                item.axes.add(axis)

    def summary(self, require_reconnect=False):
        dual_input = len(self.active) == 2 and all(x.complete for x in self.active.values())
        return_verified = (
            self.reconnect_observed
            and any(x.label == self.return_label and x.complete for x in self.active.values())
        )
        return {
            "scope": "desktop_os_input_only",
            "max_simultaneous": self.max_simultaneous,
            "connected_now": len(self.active),
            "connections": [
                {"label": x.label, "button_observed": bool(x.buttons),
                 "axis_movement_observed": bool(x.axes)}
                for x in sorted(self.active.values(), key=lambda x: x.label)
            ],
            "two_independent_os_inputs": dual_input,
            "disconnect_and_return_observed": self.reconnect_observed,
            "returned_connection_input_verified": return_verified,
            "same_physical_device_verified": False,
            "game_input_verified": False,
            "passed": dual_input and (not require_reconnect or return_verified),
        }


def run_desktop(seconds, reconnect):
    os.environ.setdefault("PYGAME_HIDE_SUPPORT_PROMPT", "1")
    try:
        import pygame
    except ImportError as exc:
        raise RuntimeError("Optional desktop dependency missing: pygame >= 2") from exc
    if pygame.version.vernum[0] < 2:
        raise RuntimeError("pygame 2 or newer is required")
    check = DesktopCheck()
    devices = {}
    try:
        pygame.display.init()
        pygame.joystick.init()
        screen = pygame.display.set_mode((660, 160))
        pygame.display.set_caption("Desktop controller check — press buttons and move both sticks")
        screen.fill((32, 48, 64))
        pygame.display.flip()

        def add(index):
            joy = pygame.joystick.Joystick(index)
            instance = joy.get_instance_id()
            if instance not in devices:
                devices[instance] = joy
                check.added(instance, [joy.get_axis(i) for i in range(joy.get_numaxes())])

        for index in range(pygame.joystick.get_count()):
            add(index)
        end = time.monotonic() + seconds
        last_screen = None
        clock = pygame.time.Clock()
        cancelled = False
        while time.monotonic() < end:
            for event in pygame.event.get():
                if event.type == pygame.QUIT:
                    cancelled = True
                    break
                if event.type == pygame.JOYDEVICEADDED:
                    try:
                        add(event.device_index)
                    except pygame.error:
                        # Device may already have been physically disconnected.
                        continue
                elif event.type == pygame.JOYDEVICEREMOVED:
                    check.removed(event.instance_id)
                    devices.pop(event.instance_id, None)
                elif event.type == pygame.JOYBUTTONDOWN:
                    check.button(event.instance_id, event.button)
                elif event.type == pygame.JOYAXISMOTION:
                    check.axis(event.instance_id, event.axis, event.value)
            if cancelled:
                break
            report = check.summary(reconnect)
            status = (report["connected_now"], report["passed"], report["connections"])
            if status != last_screen:
                pygame.display.set_caption(
                    f"Desktop check: {report['connected_now']} connected, "
                    f"{sum(x['button_observed'] and x['axis_movement_observed'] for x in report['connections'])} input OK"
                )
                last_screen = status
            clock.tick(60)
        report = check.summary(reconnect)
        report["cancelled"] = cancelled
        if cancelled:
            report["passed"] = False
        return report
    except pygame.error as exc:
        raise RuntimeError(str(exc)) from exc
    finally:
        devices.clear()
        pygame.joystick.quit()
        pygame.display.quit()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--seconds", type=int, default=60)
    parser.add_argument("--require-reconnect", action="store_true")
    args = parser.parse_args()
    if not 5 <= args.seconds <= 300:
        parser.error("--seconds must be between 5 and 300")
    try:
        report = run_desktop(args.seconds, args.require_reconnect)
    except (RuntimeError, OSError) as exc:
        parser.exit(2, f"NOT_TESTED: {exc}\n")
    print(json.dumps(report, ensure_ascii=False, indent=2))
    return 0 if report["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
