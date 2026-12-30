"""Desktop compatibility shim for exteraGram hook_utils."""

import importlib
from typing import Any, Optional


def find_class(name: str) -> Optional[Any]:
    if not name or not isinstance(name, str):
        return None
    parts = name.split(".")
    for split_idx in range(len(parts) - 1, 0, -1):
        mod_name = ".".join(parts[:split_idx])
        attr_chain = parts[split_idx:]
        try:
            obj: Any = importlib.import_module(mod_name)
            for attr in attr_chain:
                obj = getattr(obj, attr)
            return obj
        except Exception:
            continue
    return None


def get_private_field(obj: Any, field_name: str) -> Any:
    return getattr(obj, field_name, None)


def set_private_field(obj: Any, field_name: str, value: Any) -> bool:
    try:
        setattr(obj, field_name, value)
        return True
    except Exception:
        return False


def get_private_static_field(cls: Any, field_name: str) -> Any:
    return getattr(cls, field_name, None)


def set_private_static_field(cls: Any, field_name: str, value: Any) -> bool:
    try:
        setattr(cls, field_name, value)
        return True
    except Exception:
        return False
