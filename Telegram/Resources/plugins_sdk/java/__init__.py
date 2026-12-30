"""Minimal Java/Chaquopy compatibility shim for exteraGram plugins on Desktop."""

class _JavaMeta(type):
    def __getattr__(cls, name):
        return _Stub(name)

class _Stub(metaclass=_JavaMeta):
    def __init__(self, *args, **kwargs):
        pass
    def __call__(self, *args, **kwargs):
        return _Stub()
    def __getattr__(self, name):
        if name.startswith("__") and name.endswith("__"):
            raise AttributeError(name)
        return _Stub(name)
    def __int__(self): return 0
    def __float__(self): return 0.0
    def __bool__(self): return False
    def __str__(self): return ""
    def __iter__(self): return iter(())

class _ProxyBase:
    pass

def dynamic_proxy(*ifaces):
    return _ProxyBase

def jarray(elem_type):
    def _factory(data):
        if isinstance(data, int):
            return [0] * data
        return list(data)
    return _factory

def jclass(name: str):
    from hook_utils import find_class
    return find_class(name) or _Stub

jint = int
jlong = int
jfloat = float
jboolean = bool
