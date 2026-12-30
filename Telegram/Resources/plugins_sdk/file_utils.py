"""Desktop compatibility shim for exteraGram file_utils."""

import os
from typing import Any, Dict, List

from win_utils import get_known_folders


class FilesController:
    @staticmethod
    def get_known_dirs() -> Dict[str, str]:
        return get_known_folders()

    @staticmethod
    def read_text(path: str, encoding: str = "utf-8") -> str:
        with open(path, "r", encoding=encoding) as f:
            return f.read()

    @staticmethod
    def write_text(path: str, content: str, encoding: str = "utf-8") -> None:
        os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
        with open(path, "w", encoding=encoding) as f:
            f.write(content)

    @staticmethod
    def list_dir(path: str) -> List[str]:
        return sorted(os.listdir(path)) if os.path.isdir(path) else []
