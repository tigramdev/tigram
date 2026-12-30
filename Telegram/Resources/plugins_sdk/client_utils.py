"""Host bridge utilities exposed to plugins (exteraGram-compatible + TiGram Desktop host)."""

import contextlib
import contextvars
import json
import threading
from typing import Any, Callable, Dict, Optional, Union

STAGE_QUEUE = "stageQueue"
GLOBAL_QUEUE = "globalQueue"
CACHE_CLEAR_QUEUE = "cacheClearQueue"
SEARCH_QUEUE = "searchQueue"
PHONE_BOOK_QUEUE = "phoneBookQueue"
THEME_QUEUE = "themeQueue"
EXTERNAL_NETWORK_QUEUE = "externalNetworkQueue"
PLUGINS_QUEUE = "pluginsQueue"

_hook_account = contextvars.ContextVar("extera_hook_account", default=0)

_run_on_ui_cb: Optional[Callable[..., None]] = None
_show_toast_cb: Optional[Callable[[str], None]] = None
_send_message_cb: Optional[Callable[..., None]] = None
_edit_message_cb: Optional[Callable[..., None]] = None
_delete_message_cb: Optional[Callable[..., None]] = None
_open_chat_cb: Optional[Callable[[str], None]] = None
_get_current_chat_cb: Optional[Callable[[], str]] = None
_get_user_info_cb: Optional[Callable[[], str]] = None
_copy_to_clipboard_cb: Optional[Callable[[str], None]] = None
_get_clipboard_cb: Optional[Callable[[], str]] = None
_open_plugins_settings_cb: Optional[Callable[[], None]] = None
_notify_star_balance_cb: Optional[Callable[[], None]] = None

toasts_history = []
sent_messages_history = []


def bind_host(
    run_on_ui: Optional[Callable[..., None]] = None,
    show_toast_fn: Optional[Callable[[str], None]] = None,
    send_message_fn: Optional[Callable[..., None]] = None,
    edit_message_fn: Optional[Callable[..., None]] = None,
    delete_message_fn: Optional[Callable[..., None]] = None,
    open_chat_fn: Optional[Callable[[str], None]] = None,
    get_current_chat_fn: Optional[Callable[[], str]] = None,
    get_user_info_fn: Optional[Callable[[], str]] = None,
    copy_to_clipboard_fn: Optional[Callable[[str], None]] = None,
    get_clipboard_fn: Optional[Callable[[], str]] = None,
    open_plugins_settings_fn: Optional[Callable[[], None]] = None,
    notify_star_balance_fn: Optional[Callable[[], None]] = None,
) -> None:
    global _run_on_ui_cb, _show_toast_cb, _send_message_cb, _edit_message_cb
    global _delete_message_cb, _open_chat_cb, _get_current_chat_cb, _get_user_info_cb
    global _copy_to_clipboard_cb, _get_clipboard_cb, _open_plugins_settings_cb
    global _notify_star_balance_cb
    if run_on_ui is not None:
        _run_on_ui_cb = run_on_ui
    if show_toast_fn is not None:
        _show_toast_cb = show_toast_fn
    if send_message_fn is not None:
        _send_message_cb = send_message_fn
    if edit_message_fn is not None:
        _edit_message_cb = edit_message_fn
    if delete_message_fn is not None:
        _delete_message_cb = delete_message_fn
    if open_chat_fn is not None:
        _open_chat_cb = open_chat_fn
    if get_current_chat_fn is not None:
        _get_current_chat_cb = get_current_chat_fn
    if get_user_info_fn is not None:
        _get_user_info_cb = get_user_info_fn
    if copy_to_clipboard_fn is not None:
        _copy_to_clipboard_cb = copy_to_clipboard_fn
    if get_clipboard_fn is not None:
        _get_clipboard_cb = get_clipboard_fn
    if open_plugins_settings_fn is not None:
        _open_plugins_settings_cb = open_plugins_settings_fn
    if notify_star_balance_fn is not None:
        _notify_star_balance_cb = notify_star_balance_fn


def notify_star_balance_changed() -> None:
    if _notify_star_balance_cb is not None:
        _notify_star_balance_cb()


def get_notification_center(account: Optional[int] = None) -> Any:
    from org.telegram.messenger import NotificationCenter
    return NotificationCenter.getInstance(account or 0)


class _TaskHandle:
    def __init__(self, timer: Optional[threading.Timer] = None) -> None:
        self._timer = timer
        self.cancelled = False

    def cancel(self) -> None:
        self.cancelled = True
        if self._timer is not None:
            self._timer.cancel()


def run_on_ui_thread(fn: Callable[[], None], delay: int = 0) -> None:
    if _run_on_ui_cb is not None:
        try:
            _run_on_ui_cb(fn, int(delay))
            return
        except TypeError:
            _run_on_ui_cb(fn)
            return
    if delay and delay > 0:
        t = threading.Timer(delay / 1000.0, fn)
        t.daemon = True
        t.start()
    else:
        fn()


def run_on_queue(fn: Callable[[], None], queue_name: str = PLUGINS_QUEUE, delay: int = 0) -> _TaskHandle:
    """Execute callable on a background daemon thread (optional delay in milliseconds)."""
    handle = _TaskHandle()

    def _runner() -> None:
        if handle.cancelled:
            return
        try:
            fn()
        except Exception:
            pass

    if delay and delay > 0:
        timer = threading.Timer(delay / 1000.0, _runner)
        timer.daemon = True
        handle._timer = timer
        timer.start()
    else:
        t = threading.Thread(target=_runner, daemon=True, name=f"tigram-{queue_name}")
        t.start()
    return handle


def show_toast(text: str) -> None:
    msg = str(text)
    toasts_history.append(msg)
    if _show_toast_cb is not None:
        _show_toast_cb(msg)


def send_message(
    peer_or_params: Union[int, str, Dict[str, Any]],
    text: Optional[str] = None,
    *,
    reply_to_msg_id: int = 0,
    parse_mode: Optional[str] = None,
    account: Optional[int] = None,
) -> None:
    """Supports both exteraGram dict form send_message({'peer': id, 'message': text}) and send_message(peer, text)."""
    if isinstance(peer_or_params, dict):
        peer = peer_or_params.get("peer", 0)
        msg_text = str(peer_or_params.get("message", ""))
        reply_id = int(peer_or_params.get("replyToMsg") or 0)
    else:
        peer = peer_or_params
        msg_text = str(text or "")
        reply_id = int(reply_to_msg_id or 0)

    sent_messages_history.append((peer, msg_text, reply_id))
    if _send_message_cb is not None:
        try:
            _send_message_cb(str(peer), msg_text, reply_id)
        except TypeError:
            _send_message_cb(str(peer), msg_text)


def edit_message(peer_id: Union[int, str], msg_id: int, text: str) -> None:
    if _edit_message_cb is not None:
        _edit_message_cb(str(peer_id), int(msg_id), str(text))


def delete_message(peer_id: Union[int, str], msg_id: int, revoke: bool = True) -> None:
    if _delete_message_cb is not None:
        _delete_message_cb(str(peer_id), int(msg_id), bool(revoke))


def open_chat(peer_or_username: Union[int, str]) -> None:
    if _open_chat_cb is not None:
        _open_chat_cb(str(peer_or_username))


def get_current_chat() -> Dict[str, Any]:
    if _get_current_chat_cb is not None:
        try:
            raw = _get_current_chat_cb()
            return json.loads(raw) if raw else {}
        except Exception:
            return {}
    return {}


def get_user_info() -> Dict[str, Any]:
    if _get_user_info_cb is not None:
        try:
            raw = _get_user_info_cb()
            return json.loads(raw) if raw else {}
        except Exception:
            return {}
    return {}


def copy_to_clipboard(text: str) -> None:
    if _copy_to_clipboard_cb is not None:
        _copy_to_clipboard_cb(str(text))


def get_clipboard() -> str:
    if _get_clipboard_cb is not None:
        return _get_clipboard_cb()
    return ""


def open_plugins_settings() -> None:
    if _open_plugins_settings_cb is not None:
        _open_plugins_settings_cb()


# exteraGram compatibility helpers
def get_selected_account() -> int:
    return 0


def get_hook_account() -> int:
    return _hook_account.get()


@contextlib.contextmanager
def account_scope(account: int):
    token = _hook_account.set(account)
    try:
        yield
    finally:
        _hook_account.reset(token)


def send_request(request: Any, fn: Callable[[Any, Any], None], *, account: Optional[int] = None) -> int:
    return 0


def get_last_fragment() -> Any:
    return None


def get_messages_controller(account: Optional[int] = None) -> Any:
    return None


def get_user_config(account: Optional[int] = None) -> Any:
    return None


def get_account_instance(account: Optional[int] = None) -> Any:
    return None


def get_send_messages_helper(account: Optional[int] = None) -> Any:
    return None
