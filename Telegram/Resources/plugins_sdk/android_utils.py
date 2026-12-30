"""exteraGram android_utils compatibility module for TiGram Desktop."""

from typing import Any, Callable

from client_utils import copy_to_clipboard as _copy_cb
from client_utils import run_on_ui_thread as _run_ui
from log_utils import get_logger


def run_on_ui_thread(func: Callable[[], None], delay: int = 0) -> None:
    _run_ui(func, delay=delay)


def log(data: Any) -> None:
    get_logger("plugin").log(str(data))


def copy_to_clipboard(text: str) -> None:
    _copy_cb(str(text))
    from ui.bulletin import BulletinHelper
    BulletinHelper.show_copied_to_clipboard()


def R(fn: Callable[[], Any]) -> Callable[[], Any]:
    if not callable(fn):
        raise TypeError("fn must be callable")
    return fn


class OnClickListener:
    def __init__(self, fn: Callable[..., Any]) -> None:
        self._fn = fn

    def onClick(self, view: Any = None) -> None:
        self._fn(view)


class OnLongClickListener:
    def __init__(self, fn: Callable[..., Any]) -> None:
        self._fn = fn

    def onLongClick(self, view: Any = None) -> bool:
        res = self._fn(view)
        return True if res is None else bool(res)
