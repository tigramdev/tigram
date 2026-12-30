"""exteraGram-compatible declarative Settings UI dataclasses."""

from dataclasses import dataclass, field
from typing import Any, Callable, Dict, List, Optional


@dataclass
class Header:
    text: str
    type: str = field(default="header", init=False)


@dataclass
class Divider:
    text: Optional[str] = None
    type: str = field(default="divider", init=False)


@dataclass
class Switch:
    key: str
    text: str
    default: bool = False
    subtext: Optional[str] = None
    icon: Optional[str] = None
    on_change: Optional[Callable[[bool], None]] = field(default=None, compare=False, repr=False)
    type: str = field(default="switch", init=False)


@dataclass
class Input:
    key: str
    text: str
    default: str = ""
    subtext: Optional[str] = None
    icon: Optional[str] = None
    on_change: Optional[Callable[[str], None]] = field(default=None, compare=False, repr=False)
    type: str = field(default="input", init=False)


@dataclass
class EditText:
    key: str
    hint: str = ""
    default: str = ""
    multiline: bool = False
    max_length: int = 256
    on_change: Optional[Callable[[str], None]] = field(default=None, compare=False, repr=False)
    type: str = field(default="edit_text", init=False)


@dataclass
class Selector:
    key: str
    text: str
    default: int = 0
    items: List[str] = field(default_factory=list)
    icon: Optional[str] = None
    on_change: Optional[Callable[[int], None]] = field(default=None, compare=False, repr=False)
    type: str = field(default="selector", init=False)


@dataclass
class Text:
    text: str
    subtext: Optional[str] = None
    icon: Optional[str] = None
    accent: bool = False
    red: bool = False
    on_click: Optional[Callable[[], None]] = field(default=None, compare=False, repr=False)
    type: str = field(default="text", init=False)


def serialize_settings(items: List[Any], current_values: Dict[str, Any]) -> List[Dict[str, Any]]:
    """Convert declarative setting objects to JSON-serializable dicts for C++/Qt."""
    result: List[Dict[str, Any]] = []
    for idx, item in enumerate(items or []):
        t = getattr(item, "type", "")
        entry: Dict[str, Any] = {
            "index": idx,
            "type": t,
            "key": getattr(item, "key", "") or "",
            "text": getattr(item, "text", None) or "",
            "subtext": getattr(item, "subtext", None) or "",
            "hint": getattr(item, "hint", None) or "",
            "accent": bool(getattr(item, "accent", False)),
            "red": bool(getattr(item, "red", False)),
            "multiline": bool(getattr(item, "multiline", False)),
            "max_length": int(getattr(item, "max_length", 256)),
            "items": list(getattr(item, "items", []) or []),
            "bool_value": False,
            "int_value": 0,
            "string_value": "",
        }
        key = entry["key"]
        if t == "switch":
            entry["bool_value"] = bool(current_values.get(key, item.default))
        elif t == "selector":
            entry["int_value"] = int(current_values.get(key, item.default))
        elif t in ("input", "edit_text"):
            entry["string_value"] = str(current_values.get(key, item.default))
        result.append(entry)
    return result
