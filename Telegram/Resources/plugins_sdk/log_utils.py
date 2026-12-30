"""Ring-buffer per-plugin logger."""

from collections import deque
from datetime import datetime
from typing import Deque, Dict, List

_MAX_LINES = 500
_BUFFERS: Dict[str, Deque[str]] = {}


class PluginLogger:
    def __init__(self, plugin_id: str) -> None:
        self.plugin_id = plugin_id

    def _append(self, level: str, message: str) -> None:
        buf = _BUFFERS.setdefault(self.plugin_id, deque(maxlen=_MAX_LINES))
        ts = datetime.now().strftime("%H:%M:%S")
        buf.append(f"[{ts}] [{level}] {message}")

    def log(self, message: str) -> None:
        self._append("INFO", str(message))

    def error(self, message: str) -> None:
        self._append("ERROR", str(message))


def get_logger(plugin_id: str) -> PluginLogger:
    return PluginLogger(plugin_id)


def get_logs(plugin_id: str) -> List[str]:
    buf = _BUFFERS.get(plugin_id)
    return list(buf) if buf else []


def clear_logs(plugin_id: str) -> None:
    buf = _BUFFERS.get(plugin_id)
    if buf is not None:
        buf.clear()
