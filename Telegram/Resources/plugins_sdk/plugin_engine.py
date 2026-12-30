"""Plugin lifecycle manager, hook bus, and settings persistence for MakuGram."""

import importlib.machinery
import importlib.util
import json
import os
import re
import shutil
import traceback
from dataclasses import asdict
from types import SimpleNamespace
from typing import Any, Dict, List, Optional, Tuple

from base_plugin import (
    BasePlugin,
    HookResult,
    HookStrategy,
    MenuItemData,
    MenuItemType,
    PluginMetadata,
    clear_plugin_method_hooks,
    get_registered_method_hooks,
)
from log_utils import clear_logs, get_logger, get_logs
from metadata_parser import parse_metadata_from_file
from ui.settings import serialize_settings


_SAFE_ID_RE = re.compile(r"[^a-zA-Z0-9_.-]+")


def _sanitize_id(plugin_id: str) -> str:
    return _SAFE_ID_RE.sub("_", plugin_id.strip()) or "plugin"


class PluginEngine:
    def __init__(self, plugins_dir: str) -> None:
        self.plugins_dir = os.path.abspath(plugins_dir)
        self.settings_dir = os.path.join(self.plugins_dir, ".settings")
        self.state_path = os.path.join(self.plugins_dir, "state.json")
        os.makedirs(self.plugins_dir, exist_ok=True)
        os.makedirs(self.settings_dir, exist_ok=True)

        self._state: Dict[str, Any] = {"safe_mode": False, "enabled": {}}
        self._metadata: Dict[str, PluginMetadata] = {}
        self._paths: Dict[str, str] = {}
        self._instances: Dict[str, BasePlugin] = {}
        self._errors: Dict[str, str] = {}
        self._load_state()

    def _load_state(self) -> None:
        if os.path.isfile(self.state_path):
            try:
                with open(self.state_path, "r", encoding="utf-8") as f:
                    data = json.load(f)
                if isinstance(data, dict):
                    self._state["safe_mode"] = bool(data.get("safe_mode", False))
                    self._state["enabled"] = dict(data.get("enabled", {}))
            except Exception:
                pass

    def _save_state(self) -> None:
        os.makedirs(self.plugins_dir, exist_ok=True)
        with open(self.state_path, "w", encoding="utf-8") as f:
            json.dump(self._state, f, indent=2, ensure_ascii=False)

    def _settings_file(self, plugin_id: str) -> str:
        return os.path.join(self.settings_dir, f"{_sanitize_id(plugin_id)}.json")

    def _load_plugin_settings(self, plugin_id: str) -> Dict[str, Any]:
        path = self._settings_file(plugin_id)
        if os.path.isfile(path):
            try:
                with open(path, "r", encoding="utf-8") as f:
                    data = json.load(f)
                return data if isinstance(data, dict) else {}
            except Exception:
                return {}
        return {}

    def _save_plugin_settings(self, plugin_id: str, values: Dict[str, Any]) -> None:
        os.makedirs(self.settings_dir, exist_ok=True)
        with open(self._settings_file(plugin_id), "w", encoding="utf-8") as f:
            json.dump(values, f, indent=2, ensure_ascii=False)

    def is_safe_mode(self) -> bool:
        return bool(self._state.get("safe_mode", False))

    def set_safe_mode(self, enabled: bool) -> None:
        self._state["safe_mode"] = bool(enabled)
        self._save_state()
        if enabled:
            for pid in list(self._instances.keys()):
                self.unload_plugin(pid)
        else:
            self.load_all()

    def scan(self) -> List[str]:
        os.makedirs(self.plugins_dir, exist_ok=True)
        found: Dict[str, PluginMetadata] = {}
        paths: Dict[str, str] = {}
        for entry in sorted(os.listdir(self.plugins_dir)):
            if entry.startswith(("_", ".")):
                continue
            if not entry.lower().endswith((".plugin", ".py")):
                continue
            full = os.path.join(self.plugins_dir, entry)
            if not os.path.isfile(full):
                continue
            try:
                meta = parse_metadata_from_file(full)
                found[meta.id] = meta
                paths[meta.id] = full
                if self._errors.get(meta.id, "").startswith("Parse error:"):
                    self._errors.pop(meta.id, None)
            except Exception as exc:
                fallback = os.path.splitext(entry)[0]
                found[fallback] = PluginMetadata(id=fallback, name=fallback)
                paths[fallback] = full
                self._errors[fallback] = f"Parse error: {exc}"
        self._metadata = found
        self._paths = paths
        return list(found.keys())

    def _is_enabled(self, plugin_id: str) -> bool:
        return bool(self._state["enabled"].get(plugin_id, False))

    def list_plugins(self) -> List[Dict[str, Any]]:
        self.scan()
        result: List[Dict[str, Any]] = []
        for pid, meta in self._metadata.items():
            info = asdict(meta)
            info["file_path"] = self._paths.get(pid, "")
            info["enabled"] = self._is_enabled(pid)
            info["loaded"] = pid in self._instances
            info["error"] = self._errors.get(pid, "")
            result.append(info)
        return result

    def install_plugin_file(self, src_path: str, enable: bool = True) -> Dict[str, Any]:
        if not os.path.isfile(src_path):
            raise FileNotFoundError(f"Plugin file not found: {src_path}")
        meta = parse_metadata_from_file(src_path)
        dest_name = f"{_sanitize_id(meta.id)}.plugin"
        dest_path = os.path.join(self.plugins_dir, dest_name)
        if os.path.abspath(src_path) != os.path.abspath(dest_path):
            shutil.copy2(src_path, dest_path)
        self._metadata[meta.id] = meta
        self._paths[meta.id] = dest_path
        self._state["enabled"][meta.id] = bool(enable)
        self._save_state()
        if enable and not self.is_safe_mode():
            self.unload_plugin(meta.id)
            self.load_plugin(meta.id)
        return {
            **asdict(meta),
            "file_path": dest_path,
            "enabled": bool(enable),
            "loaded": meta.id in self._instances,
            "error": self._errors.get(meta.id, ""),
        }

    def load_all(self) -> None:
        ids = self.scan()
        if self.is_safe_mode():
            return
        for pid in ids:
            if self._is_enabled(pid) and pid not in self._instances:
                self.load_plugin(pid)

    def load_plugin(self, plugin_id: str) -> bool:
        if self.is_safe_mode():
            return False
        if plugin_id not in self._paths:
            self.scan()
        path = self._paths.get(plugin_id)
        if not path or not os.path.isfile(path):
            self._errors[plugin_id] = "File not found"
            return False
        if plugin_id in self._instances:
            return True
        logger = get_logger(plugin_id)
        try:
            module_name = f"_maku_plugin_{_sanitize_id(plugin_id)}"
            loader = importlib.machinery.SourceFileLoader(module_name, path)
            spec = importlib.util.spec_from_loader(module_name, loader)
            if spec is None or spec.loader is None:
                raise RuntimeError("Could not create import spec")
            module = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(module)

            plugin_cls = None
            for attr_name in dir(module):
                obj = getattr(module, attr_name)
                if isinstance(obj, type) and issubclass(obj, BasePlugin) and obj is not BasePlugin:
                    plugin_cls = obj
                    break
            if plugin_cls is None:
                raise RuntimeError("No BasePlugin subclass found in file")

            instance = plugin_cls()
            meta = self._metadata.get(plugin_id)
            instance._engine = self
            instance._plugin_id = plugin_id
            if meta:
                instance.id = instance.id or meta.id
                instance.name = instance.name or meta.name
                instance.description = instance.description or meta.description
                instance.author = instance.author or meta.author
                instance.version = instance.version or meta.version
            instance._settings_store = self._load_plugin_settings(plugin_id)
            instance.on_plugin_load()
            self._instances[plugin_id] = instance
            self._errors.pop(plugin_id, None)
            logger.log(f"Loaded {instance.name} v{instance.version}")
            return True
        except Exception as exc:
            tb = traceback.format_exc()
            self._errors[plugin_id] = str(exc)
            logger.error(tb)
            return False

    def unload_plugin(self, plugin_id: str) -> None:
        instance = self._instances.pop(plugin_id, None)
        if instance is None:
            return
        logger = get_logger(plugin_id)
        for cleanup in reversed(instance._cleanups):
            try:
                cleanup()
            except Exception:
                logger.error(traceback.format_exc())
        instance._cleanups.clear()
        try:
            instance.on_plugin_unload()
        except Exception:
            logger.error(traceback.format_exc())
        clear_plugin_method_hooks(plugin_id)
        logger.log(f"Unloaded {plugin_id}")

    def reload_all(self) -> None:
        for pid in list(self._instances.keys()):
            self.unload_plugin(pid)
        self.load_all()

    def set_enabled(self, plugin_id: str, enabled: bool) -> bool:
        self._state["enabled"][plugin_id] = bool(enabled)
        self._save_state()
        if enabled:
            return self.load_plugin(plugin_id)
        self.unload_plugin(plugin_id)
        return True

    def delete_plugin(self, plugin_id: str) -> bool:
        self.unload_plugin(plugin_id)
        path = self._paths.pop(plugin_id, None)
        self._metadata.pop(plugin_id, None)
        self._errors.pop(plugin_id, None)
        self._state["enabled"].pop(plugin_id, None)
        self._save_state()
        if path and os.path.isfile(path):
            os.remove(path)
            return True
        return False

    # Settings UI bridge
    def get_plugin_settings_schema(self, plugin_id: str) -> List[Dict[str, Any]]:
        instance = self._instances.get(plugin_id)
        if instance is None:
            return []
        try:
            items = instance.create_settings() or []
            instance._cached_settings = items
            return serialize_settings(items, instance._settings_store)
        except Exception:
            get_logger(plugin_id).error(traceback.format_exc())
            return []

    def update_plugin_setting(self, plugin_id: str, key: str, value: Any) -> bool:
        instance = self._instances.get(plugin_id)
        if instance is None:
            return False
        instance.set_setting(key, value)
        try:
            if not instance._cached_settings:
                instance._cached_settings = instance.create_settings() or []
            for item in instance._cached_settings:
                if getattr(item, "key", None) == key:
                    cb = getattr(item, "on_change", None)
                    if callable(cb):
                        cb(value)
                    break
            return True
        except Exception:
            get_logger(plugin_id).error(traceback.format_exc())
            return False

    def trigger_setting_click(self, plugin_id: str, index: int) -> bool:
        instance = self._instances.get(plugin_id)
        if instance is None:
            return False
        try:
            if not instance._cached_settings:
                instance._cached_settings = instance.create_settings() or []
            if 0 <= index < len(instance._cached_settings):
                cb = getattr(instance._cached_settings[index], "on_click", None)
                if callable(cb):
                    cb()
                    return True
        except Exception:
            get_logger(plugin_id).error(traceback.format_exc())
        return False

    # Hook bus
    def dispatch_send_message(self, account: int, peer_id: int, text: str) -> Dict[str, Any]:
        current_text = str(text)
        modified = False
        ordered: List[Tuple[int, str, BasePlugin]] = [
            (inst._send_message_hook_priority, pid, inst)
            for pid, inst in self._instances.items()
            if inst._send_message_hook_priority is not None
        ]
        ordered.sort(key=lambda t: (-t[0], t[1]))
        for _, pid, inst in ordered:
            params = SimpleNamespace(peer=peer_id, message=current_text)
            try:
                res = inst.on_send_message_hook(account, params)
            except Exception:
                get_logger(pid).error(traceback.format_exc())
                continue
            if not isinstance(res, HookResult):
                continue
            if res.strategy == HookStrategy.CANCEL:
                return {"strategy": "CANCEL", "text": current_text}
            if res.strategy in (HookStrategy.MODIFY, HookStrategy.MODIFY_FINAL):
                if res.text is not None:
                    current_text = str(res.text)
                elif getattr(res.params, "message", None) is not None:
                    current_text = str(res.params.message)
                elif params.message != current_text:
                    current_text = str(params.message)
                modified = True
                if res.strategy == HookStrategy.MODIFY_FINAL:
                    return {"strategy": "MODIFY_FINAL", "text": current_text}
        return {"strategy": "MODIFY" if modified else "DEFAULT", "text": current_text}

    def dispatch_message_deleted(self, peer_id: int, msg_id: int, text: str) -> None:
        ordered = [
            (inst._deleted_hook_priority, pid, inst)
            for pid, inst in self._instances.items()
            if inst._deleted_hook_priority is not None
        ]
        ordered.sort(key=lambda t: (-t[0], t[1]))
        for _, pid, inst in ordered:
            try:
                inst.on_message_deleted_hook(int(peer_id), int(msg_id), str(text))
            except Exception:
                get_logger(pid).error(traceback.format_exc())

    def dispatch_message_edited(self, peer_id: int, msg_id: int, old_text: str, new_text: str) -> None:
        ordered = [
            (inst._edited_hook_priority, pid, inst)
            for pid, inst in self._instances.items()
            if inst._edited_hook_priority is not None
        ]
        ordered.sort(key=lambda t: (-t[0], t[1]))
        for _, pid, inst in ordered:
            try:
                inst.on_message_edited_hook(int(peer_id), int(msg_id), str(old_text), str(new_text))
            except Exception:
                get_logger(pid).error(traceback.format_exc())

    # Menu items
    def get_menu_items(self, menu_type: str) -> List[Dict[str, Any]]:
        items: List[Dict[str, Any]] = []
        for pid, inst in self._instances.items():
            for m in inst._menu_items:
                mt = m.menu_type.value if isinstance(m.menu_type, MenuItemType) else str(m.menu_type)
                if mt == menu_type:
                    items.append({
                        "plugin_id": pid,
                        "item_id": m.item_id,
                        "menu_type": mt,
                        "text": m.text,
                        "subtext": m.subtext,
                        "icon": m.icon,
                        "priority": m.priority,
                    })
        items.sort(key=lambda d: (-int(d["priority"]), d["plugin_id"], d["item_id"]))
        return items

    def trigger_menu_item(self, plugin_id: str, item_id: str, context: Optional[Dict[str, Any]] = None) -> bool:
        inst = self._instances.get(plugin_id)
        if inst is None:
            return False
        for m in inst._menu_items:
            if m.item_id == item_id and callable(m.on_click):
                try:
                    m.on_click(context or {})
                    return True
                except Exception:
                    get_logger(plugin_id).error(traceback.format_exc())
                    return False
        return False

    # Logs
    def get_plugin_logs(self, plugin_id: str) -> List[str]:
        return get_logs(plugin_id)

    def clear_plugin_logs(self, plugin_id: str) -> None:
        clear_logs(plugin_id)

    def query_fake_balance(self, is_ton: bool) -> Optional[Tuple[int, int]]:
        hooks = get_registered_method_hooks("StarsController", "getBalance")
        if not hooks:
            return None
        from org.telegram.ui.Stars import _MethodDesc, _StarsAmount
        initial = _StarsAmount(0, 0)
        sentinel = object()

        class _HookParam:
            def __init__(self, ton_flag: bool) -> None:
                self.method = _MethodDesc("StarsAmount")
                self.thisObject = SimpleNamespace(ton=bool(ton_flag))
                self._result = initial
                self._changed = False

            def getResult(self) -> Any:
                return self._result

            def setResult(self, val: Any) -> None:
                self._result = val
                self._changed = True

        param = _HookParam(is_ton)
        for hook in hooks:
            try:
                hook.after_hooked_method(param)
            except Exception as exc:
                get_logger("fake_balance").log(f"hook error: {exc}")
        if not param._changed or param._result is None:
            return None
        amount = int(getattr(param._result, "amount", 0))
        nanos = int(getattr(param._result, "nanos", 0))
        return (amount, nanos)
