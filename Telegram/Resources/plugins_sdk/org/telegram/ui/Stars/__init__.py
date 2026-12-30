"""Compatibility shim for org.telegram.ui.Stars.StarsController."""

class _StarsAmount:
    def __init__(self, amount=0, nanos=0):
        self.amount = int(amount)
        self.nanos = int(nanos)
    def getClass(self):
        return self.__class__
    @classmethod
    def newInstance(cls):
        return cls(0, 0)

class _MethodDesc:
    def __init__(self, ret_name="StarsAmount"):
        self._ret_name = ret_name
    def getReturnType(self):
        return self
    def getName(self):
        return self._ret_name

class StarsController:
    def __init__(self, ton=False):
        self.ton = bool(ton)

    def getBalance(self):
        return _StarsAmount(0, 0)
