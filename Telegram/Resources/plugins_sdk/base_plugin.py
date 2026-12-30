"""exteraGram-compatible Python Plugin SDK for TiGram Desktop."""

from dataclasses import dataclass, field
from enum import Enum
from typing import Any, Callable, List, Optional

from log_utils import get_logger


@dataclass
class PluginMetadata:
    id: str
    name: str
    description: str = ""
    author: str = ""
    version: str = "1.0.0"
    min_version: str = ""
    requirements: List[str] = field(default_factory=list)
    icon: str = ""


class HookStrategy(Enum):
    DEFAULT = "DEFAULT"
    CANCEL = "CANCEL"
    MODIFY = "MODIFY"
    MODIFY_FINAL = "MODIFY_FINAL"


class AppEvent(Enum):
    START = "START"
    STOP = "STOP"
    PAUSE = "PAUSE"
    RESUME = "RESUME"


@dataclass
class HookResult:
    strategy: HookStrategy = HookStrategy.DEFAULT
    text: Optional[str] = None
    params: Any = None
    request: Any = None
    response: Any = None
    update: Any = None
    updates: Any = None
    error: Any = None


@dataclass
class SendMessageParams:
    peer: Any = 0
    message: str = ""
    replyToMsg: Any = None
    replyToTopMsg: Any = None
    entities: Optional[List[Any]] = None
    noWebPage: bool = False
    scheduleDate: int = 0
    params: Any = None


class PluginError(Exception):
    plugin_id: Optional[str]

    def __init__(self, message: str, plugin_id: Optional[str] = None):
        super().__init__(message)
        self.plugin_id = plugin_id


class XposedHook:
    pass


class MethodHook(XposedHook):
    def before_hooked_method(self, param: Any) -> None:
        pass

    def after_hooked_method(self, param: Any) -> None:
        pass


class MethodReplacement(XposedHook):
    def replace_hooked_method(self, param: Any) -> Any:
        return None


class HookFilter(Enum):
    RESULT_NOT_NULL = "RESULT_NOT_NULL"
    ARGUMENT_NOT_NULL = "ARGUMENT_NOT_NULL"
    CONDITION = "CONDITION"


class MenuItemType(Enum):
    MESSAGE_CONTEXT_MENU = "message_context_menu"
    DRAWER_MENU = "drawer_menu"
    MAIN_MENU = "main_menu"
    CHAT_ACTION_MENU = "chat_action_menu"
    PROFILE_ACTION_MENU = "profile_action_menu"


@dataclass
class MenuItemData:
    menu_type: MenuItemType
    item_id: str
    text: str
    subtext: str = ""
    icon: str = ""
    on_click: Optional[Callable[[dict], None]] = field(default=None, compare=False, repr=False)
    priority: int = 0


_REGISTERED_METHOD_HOOKS: List[tuple] = []


def get_registered_method_hooks(class_name: str, method_name: str) -> List[Any]:
    return [h for (pid, cn, mn, h) in _REGISTERED_METHOD_HOOKS if cn == class_name and mn == method_name]


def clear_plugin_method_hooks(plugin_id: str) -> None:
    global _REGISTERED_METHOD_HOOKS
    _REGISTERED_METHOD_HOOKS = [row for row in _REGISTERED_METHOD_HOOKS if row[0] != plugin_id]


class BasePlugin:
    """Base class for all TiGram Python plugins (exteraGram-compatible API)."""

    id: str = ""
    name: str = ""
    description: str = ""
    author: str = ""
    version: str = "1.0.0"
    min_version: str = ""
    requirements: List[str] = []

    def __init__(self) -> None:
        self._engine = None
        self._plugin_id: str = self.id
        self._settings_store: dict = {}
        self._cleanups: List[Callable[[], None]] = []
        self._send_message_hook_priority: Optional[int] = None
        self._update_hooks: dict = {}
        self._deleted_hook_priority: Optional[int] = None
        self._edited_hook_priority: Optional[int] = None
        self._menu_items: List[MenuItemData] = []
        self._cached_settings: List[Any] = []
        self.logger = get_logger(self.id or self.__class__.__name__)

    # Lifecycle
    def on_plugin_load(self) -> None:
        pass

    def on_plugin_unload(self) -> None:
        pass

    def on_app_event(self, event_type: Any) -> None:
        pass

    # Settings
    def create_settings(self) -> List[Any]:
        return []

    def get_setting(self, key: str, default: Any = None) -> Any:
        return self._settings_store.get(key, default)

    def set_setting(self, key: str, value: Any) -> None:
        self._settings_store[key] = value
        if self._engine is not None and self._plugin_id:
            self._engine._save_plugin_settings(self._plugin_id, self._settings_store)

    # Hooks registration
    def add_on_send_message_hook(self, priority: int = 0) -> None:
        self._send_message_hook_priority = int(priority)

    def add_hook(self, name: str, priority: int = 0) -> None:
        self._update_hooks[str(name)] = int(priority)

    def add_deleted_message_hook(self, priority: int = 0) -> None:
        self._deleted_hook_priority = int(priority)

    def add_edited_message_hook(self, priority: int = 0) -> None:
        self._edited_hook_priority = int(priority)

    def hook_method(self, method: Any, hook: Any, priority: int = 50) -> Any:
        cls_name = getattr(method, "__qualname__", str(method)).split(".")[0]
        m_name = getattr(method, "__name__", str(method))
        entry = (self._plugin_id or self.__class__.__name__, cls_name, m_name, hook)
        _REGISTERED_METHOD_HOOKS.append(entry)
        return entry

    def hook_all_methods(self, cls: Any, method_name: str, hook: Any, priority: int = 50) -> List[Any]:
        cls_name = cls if isinstance(cls, str) else getattr(cls, "__name__", str(cls))
        entry = (self._plugin_id or self.__class__.__name__, cls_name, str(method_name), hook)
        _REGISTERED_METHOD_HOOKS.append(entry)
        return [entry]

    def unhook_method(self, unhook: Any) -> None:
        if unhook in _REGISTERED_METHOD_HOOKS:
            _REGISTERED_METHOD_HOOKS.remove(unhook)

    # Hook callbacks
    def on_send_message_hook(self, account: int, params: Any) -> HookResult:
        return HookResult()

    def on_update_hook(self, update_name: str, account: int, update: Any) -> HookResult:
        return HookResult()

    def on_message_deleted_hook(self, peer_id: int, msg_id: int, text: str) -> None:
        pass

    def on_message_edited_hook(self, peer_id: int, msg_id: int, old_text: str, new_text: str) -> None:
        pass

    # Menus
    def add_menu_item(self, item: MenuItemData) -> None:
        self.remove_menu_item(item.item_id)
        self._menu_items.append(item)

    def remove_menu_item(self, item_id: str) -> None:
        self._menu_items = [m for m in self._menu_items if m.item_id != item_id]

    # Cleanup & logging
    def register_cleanup(self, cleanup: Callable[[], None]) -> None:
        self._cleanups.append(cleanup)

    def log(self, message: Any) -> None:
        get_logger(self._plugin_id or self.__class__.__name__).log(str(message))
