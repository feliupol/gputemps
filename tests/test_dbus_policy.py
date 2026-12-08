"""Keep the unprivileged D-Bus policy limited to telemetry and introspection."""

import unittest
import xml.etree.ElementTree as ET
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
POLICY_PATH = ROOT / "dbus" / "org.feliupol.GpuTemps.conf"


class DBusPolicyTest(unittest.TestCase):
    def test_default_context_allows_only_introspection_and_get_latest(self):
        root = ET.parse(POLICY_PATH).getroot()
        default_policy = root.find("policy[@context='default']")

        self.assertIsNotNone(default_policy)
        assert default_policy is not None
        allowed_sends = [rule.attrib for rule in default_policy.findall("allow")]

        self.assertEqual(
            allowed_sends,
            [
                {
                    "send_type": "method_call",
                    "send_destination": "org.feliupol.GpuTemps",
                    "send_path": "/org/feliupol/GpuTemps",
                    "send_interface": "org.freedesktop.DBus.Introspectable",
                    "send_member": "Introspect",
                },
                {
                    "send_type": "method_call",
                    "send_destination": "org.feliupol.GpuTemps",
                    "send_path": "/org/feliupol/GpuTemps",
                    "send_interface": "org.feliupol.GpuTemps",
                    "send_member": "GetLatest",
                },
            ],
        )


if __name__ == "__main__":
    unittest.main()
