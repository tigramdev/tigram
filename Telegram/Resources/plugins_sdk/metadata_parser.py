"""Safe AST-based plugin metadata parser (never executes plugin code)."""

import ast
import os
from typing import Any, Dict, List

from base_plugin import PluginMetadata

_METADATA_KEYS = {
    "__id__": "id",
    "__name__": "name",
    "__description__": "description",
    "__author__": "author",
    "__version__": "version",
    "__min_version__": "min_version",
    "__requirements__": "requirements",
    "__icon__": "icon",
}


def parse_metadata_from_source(source: str, fallback_id: str = "") -> PluginMetadata:
    tree = ast.parse(source)
    values: Dict[str, Any] = {}
    for node in tree.body:
        if isinstance(node, ast.Assign) and len(node.targets) == 1:
            target = node.targets[0]
            if isinstance(target, ast.Name) and target.id in _METADATA_KEYS:
                try:
                    values[_METADATA_KEYS[target.id]] = ast.literal_eval(node.value)
                except (ValueError, SyntaxError):
                    pass
    plugin_id = str(values.get("id") or fallback_id).strip()
    name = str(values.get("name") or plugin_id).strip()
    reqs_raw = values.get("requirements") or []
    reqs: List[str] = [str(x) for x in reqs_raw] if isinstance(reqs_raw, (list, tuple)) else []
    return PluginMetadata(
        id=plugin_id,
        name=name,
        description=str(values.get("description") or "").strip(),
        author=str(values.get("author") or "").strip(),
        version=str(values.get("version") or "1.0.0").strip(),
        min_version=str(values.get("min_version") or "").strip(),
        requirements=reqs,
        icon=str(values.get("icon") or "").strip(),
    )


def parse_metadata_from_file(path: str) -> PluginMetadata:
    fallback = os.path.splitext(os.path.basename(path))[0]
    with open(path, "r", encoding="utf-8-sig") as f:
        source = f.read()
    return parse_metadata_from_source(source, fallback_id=fallback)
