"""Unit tests for the MakuGram Unified exteraGram-compatible Python Plugin SDK."""

import os
import sys
import tempfile
import unittest

SDK_DIR = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
if SDK_DIR not in sys.path:
    sys.path.insert(0, SDK_DIR)

import client_utils
from metadata_parser import parse_metadata_from_source
from plugin_engine import PluginEngine


class TestPluginSDK(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.engine = PluginEngine(self.tmp.name)
        client_utils.toasts_history.clear()

    def tearDown(self):
        self.tmp.cleanup()

    def test_metadata_parser_does_not_execute(self):
        src = (
            '__id__ = "demo"\n'
            '__name__ = "Demo Plugin"\n'
            '__version__ = "2.1.0"\n'
            '__author__ = "Tester"\n'
            '__description__ = "Safe AST parse"\n'
            '__requirements__ = ["requests"]\n'
            'raise RuntimeError("MUST NOT EXECUTE")\n'
        )
        meta = parse_metadata_from_source(src)
        self.assertEqual(meta.id, "demo")
        self.assertEqual(meta.name, "Demo Plugin")
        self.assertEqual(meta.version, "2.1.0")
        self.assertEqual(meta.requirements, ["requests"])

    def test_install_examples_hooks_settings_menus(self):
        ex_dir = os.path.join(SDK_DIR, "examples")
        qc_path = os.path.join(ex_dir, "quick_commands.plugin")
        dl_path = os.path.join(ex_dir, "deleted_logger.plugin")

        info_qc = self.engine.install_plugin_file(qc_path, enable=True)
        self.assertTrue(info_qc["loaded"])
        self.assertEqual(info_qc["id"], "quick_commands")

        info_dl = self.engine.install_plugin_file(dl_path, enable=True)
        self.assertTrue(info_dl["loaded"])

        # Send message hook MODIFY
        res = self.engine.dispatch_send_message(0, 123, ".shrug")
        self.assertEqual(res["strategy"], "MODIFY")
        self.assertEqual(res["text"], r"¯\_(ツ)_/¯")

        # Settings schema + update
        schema = self.engine.get_plugin_settings_schema("quick_commands")
        self.assertGreaterEqual(len(schema), 5)
        self.engine.update_plugin_setting("quick_commands", "prefix", "!")
        res2 = self.engine.dispatch_send_message(0, 123, "!lenny")
        self.assertEqual(res2["strategy"], "MODIFY")
        self.assertEqual(res2["text"], "( ͡° ͜ʖ ͡°)")

        # Settings click callback
        text_idx = [s["index"] for s in schema if s["type"] == "text"][0]
        self.assertTrue(self.engine.trigger_setting_click("quick_commands", text_idx))
        self.assertIn("Quick Commands работает!", client_utils.toasts_history)

        # Menus
        drawer = self.engine.get_menu_items("drawer_menu")
        self.assertEqual(len(drawer), 1)
        self.assertTrue(self.engine.trigger_menu_item("quick_commands", "quick_commands_info", {}))
        ctx = self.engine.get_menu_items("message_context_menu")
        self.assertEqual(len(ctx), 1)
        self.assertTrue(self.engine.trigger_menu_item("quick_commands", "quick_commands_toast", {"text": "hello"}))
        self.assertIn("Длина: 5 симв.", client_utils.toasts_history)

        # AyuGram deleted message hook
        self.engine.update_plugin_setting("deleted_logger", "toast", True)
        self.engine.dispatch_message_deleted(42, 777, "secret text")
        logs = self.engine.get_plugin_logs("deleted_logger")
        self.assertTrue(any("secret text" in line for line in logs))
        self.assertTrue(any("Удалено #777" in t for t in client_utils.toasts_history))

        # Disable & safe mode
        self.engine.set_enabled("quick_commands", False)
        res3 = self.engine.dispatch_send_message(0, 123, "!shrug")
        self.assertEqual(res3["strategy"], "DEFAULT")
        self.engine.set_enabled("quick_commands", True)
        self.engine.set_safe_mode(True)
        self.assertEqual(len(self.engine.get_menu_items("drawer_menu")), 0)
        self.engine.set_safe_mode(False)
        self.assertEqual(len(self.engine.get_menu_items("drawer_menu")), 1)

    def test_broken_plugin_isolation(self):
        bad_file = os.path.join(self.tmp.name, "bad.py")
        with open(bad_file, "w", encoding="utf-8") as f:
            f.write(
                '__id__ = "bad"\n'
                '__name__ = "Bad"\n'
                'from base_plugin import BasePlugin\n'
                'class Bad(BasePlugin):\n'
                '    def on_plugin_load(self):\n'
                '        self.add_on_send_message_hook()\n'
                '    def on_send_message_hook(self, account, params):\n'
                '        raise ValueError("boom")\n'
            )
        self.engine.set_enabled("bad", True)
        self.assertTrue(self.engine.load_plugin("bad"))
        res = self.engine.dispatch_send_message(0, 1, "hi")
        self.assertEqual(res["strategy"], "DEFAULT")
        self.assertEqual(res["text"], "hi")
        logs = self.engine.get_plugin_logs("bad")
        self.assertTrue(any("ValueError: boom" in l for l in logs))


if __name__ == "__main__":
    unittest.main()
