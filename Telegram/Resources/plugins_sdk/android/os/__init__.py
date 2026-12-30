class Handler:
    def __init__(self, *args, **kwargs): pass
    def post(self, fn):
        if callable(fn): fn()
    def postDelayed(self, fn, delay=0): pass
    def removeCallbacks(self, fn): pass

class Looper:
    @staticmethod
    def getMainLooper(): return Looper()
