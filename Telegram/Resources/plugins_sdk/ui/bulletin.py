"""exteraGram ui.bulletin compatibility helper bridged to TiGram Toast."""

from typing import Any, Optional

from client_utils import show_toast


class BulletinHelper:
    DURATION_SHORT = 1500
    DURATION_LONG = 2750
    DURATION_PROLONG = 5000

    @classmethod
    def show_info(cls, message: str, fragment: Optional[Any] = None) -> None:
        show_toast(str(message))

    @classmethod
    def show_error(cls, message: str, fragment: Optional[Any] = None) -> None:
        show_toast(f"⚠ {message}")

    @classmethod
    def show_success(cls, message: str, fragment: Optional[Any] = None) -> None:
        show_toast(f"✓ {message}")

    @classmethod
    def show_simple(cls, text: str, icon_res_id: Any = None, fragment: Optional[Any] = None) -> None:
        show_toast(str(text))

    @classmethod
    def show_two_line(cls, title: str, subtitle: str, icon_res_id: Any = None, fragment: Optional[Any] = None) -> None:
        show_toast(f"{title}: {subtitle}")

    @classmethod
    def show_copied_to_clipboard(cls, fragment: Optional[Any] = None) -> None:
        show_toast("Скопировано в буфер обмена")
