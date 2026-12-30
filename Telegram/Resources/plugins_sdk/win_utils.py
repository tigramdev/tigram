"""Windows desktop integration API for TiGram Python plugins."""

import ctypes
import os
import platform
import shutil
import subprocess
import sys
import webbrowser
from typing import Any, Dict, List, Optional

try:
    import winreg
except ImportError:
    winreg = None

from client_utils import copy_to_clipboard as _host_copy
from client_utils import get_clipboard as _host_paste
from client_utils import show_toast

_REG_PREFIX = r"Software\TiGram\Plugins"


def get_known_folders() -> Dict[str, str]:
    home = os.path.expanduser("~")
    appdata = os.environ.get("APPDATA", os.path.join(home, "AppData", "Roaming"))
    localappdata = os.environ.get("LOCALAPPDATA", os.path.join(home, "AppData", "Local"))
    temp = os.environ.get("TEMP", os.environ.get("TMP", os.path.join(localappdata, "Temp")))
    exe_dir = os.path.dirname(os.path.abspath(sys.executable))
    return {
        "home": home,
        "desktop": os.path.join(home, "Desktop"),
        "downloads": os.path.join(home, "Downloads"),
        "documents": os.path.join(home, "Documents"),
        "pictures": os.path.join(home, "Pictures"),
        "music": os.path.join(home, "Music"),
        "videos": os.path.join(home, "Videos"),
        "appdata": appdata,
        "localappdata": localappdata,
        "temp": temp,
        "tigram_dir": exe_dir,
        "plugins_dir": os.path.join(exe_dir, "tdata", "plugins"),
    }


def get_clipboard() -> str:
    txt = _host_paste()
    if txt:
        return txt
    try:
        r = subprocess.run(
            ["powershell", "-NoProfile", "-Command", "Get-Clipboard"],
            capture_output=True,
            text=True,
            timeout=5,
            creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0),
        )
        return r.stdout.rstrip("\r\n")
    except Exception:
        return ""


def set_clipboard(text: str) -> None:
    _host_copy(str(text))


def open_path(path: str) -> bool:
    try:
        os.startfile(os.path.expandvars(os.path.expanduser(path)))
        return True
    except Exception:
        return False


def open_url(url: str) -> bool:
    try:
        return bool(webbrowser.open(str(url)))
    except Exception:
        return False


def reveal_in_explorer(path: str) -> bool:
    try:
        full = os.path.abspath(os.path.expandvars(os.path.expanduser(path)))
        subprocess.Popen(["explorer.exe", "/select,", full])
        return True
    except Exception:
        return False


def run_program(
    exe: str,
    args: Optional[List[str]] = None,
    cwd: Optional[str] = None,
    hidden: bool = False,
) -> bool:
    try:
        flags = getattr(subprocess, "CREATE_NO_WINDOW", 0) if hidden else 0
        subprocess.Popen([exe] + list(args or []), cwd=cwd, creationflags=flags)
        return True
    except Exception:
        return False


def run_command(cmd: str, timeout: int = 15) -> str:
    try:
        r = subprocess.run(
            cmd,
            shell=True,
            capture_output=True,
            text=True,
            timeout=timeout,
            creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0),
        )
        return (r.stdout + r.stderr).strip()
    except Exception as exc:
        return f"Error: {exc}"


def get_system_info() -> Dict[str, Any]:
    info: Dict[str, Any] = {
        "os": platform.platform(),
        "machine": platform.machine(),
        "hostname": platform.node(),
        "username": os.environ.get("USERNAME", ""),
        "cpu_count": os.cpu_count() or 1,
        "ram_total_mb": 0,
        "ram_free_mb": 0,
        "uptime_sec": 0,
        "disk_free_gb": 0.0,
    }
    try:
        total, used, free = shutil.disk_usage(os.environ.get("SystemDrive", "C:\\"))
        info["disk_free_gb"] = round(free / (1024 ** 3), 1)
    except Exception:
        pass
    if os.name == "nt":
        try:
            class MEMORYSTATUSEX(ctypes.Structure):
                _fields_ = [
                    ("dwLength", ctypes.c_ulong),
                    ("dwMemoryLoad", ctypes.c_ulong),
                    ("ullTotalPhys", ctypes.c_ulonglong),
                    ("ullAvailPhys", ctypes.c_ulonglong),
                    ("ullTotalPageFile", ctypes.c_ulonglong),
                    ("ullAvailPageFile", ctypes.c_ulonglong),
                    ("ullTotalVirtual", ctypes.c_ulonglong),
                    ("ullAvailVirtual", ctypes.c_ulonglong),
                    ("sullAvailExtendedVirtual", ctypes.c_ulonglong),
                ]
            ms = MEMORYSTATUSEX()
            ms.dwLength = ctypes.sizeof(MEMORYSTATUSEX)
            if ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(ms)):
                info["ram_total_mb"] = int(ms.ullTotalPhys // (1024 * 1024))
                info["ram_free_mb"] = int(ms.ullAvailPhys // (1024 * 1024))
            info["uptime_sec"] = int(ctypes.windll.kernel32.GetTickCount64() // 1000)
        except Exception:
            pass
    return info


def get_active_window_title() -> str:
    if os.name != "nt":
        return ""
    try:
        user32 = ctypes.windll.user32
        hwnd = user32.GetForegroundWindow()
        if not hwnd:
            return ""
        length = user32.GetWindowTextLengthW(hwnd)
        buf = ctypes.create_unicode_buffer(length + 1)
        user32.GetWindowTextW(hwnd, buf, length + 1)
        return buf.value
    except Exception:
        return ""


def list_running_processes() -> List[str]:
    try:
        r = subprocess.run(
            ["tasklist", "/FO", "CSV", "/NH"],
            capture_output=True,
            text=True,
            timeout=5,
            creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0),
        )
        names = set()
        for line in r.stdout.splitlines():
            if line.startswith('"'):
                names.add(line.split('"', 2)[1])
        return sorted(names)
    except Exception:
        return []


def notify(title: str, message: str) -> None:
    show_toast(f"{title}: {message}" if title else str(message))


def read_registry(subkey: str, name: str, default: Any = None) -> Any:
    if winreg is None:
        return default
    try:
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, f"{_REG_PREFIX}\\{subkey}") as k:
            val, _ = winreg.QueryValueEx(k, name)
            return val
    except Exception:
        return default


def write_registry(subkey: str, name: str, value: Any) -> bool:
    if winreg is None:
        return False
    try:
        with winreg.CreateKey(winreg.HKEY_CURRENT_USER, f"{_REG_PREFIX}\\{subkey}") as k:
            vtype = winreg.REG_DWORD if isinstance(value, int) else winreg.REG_SZ
            winreg.SetValueEx(k, name, 0, vtype, value)
            return True
    except Exception:
        return False
