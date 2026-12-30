class _ViewMeta(type):
    def __getattr__(cls, name):
        return type(name, (), {})

class MotionEvent:
    ACTION_DOWN = 0
    ACTION_UP = 1
    ACTION_MOVE = 2
    ACTION_CANCEL = 3

class Surface:
    ROTATION_0 = 0
    ROTATION_90 = 1
    ROTATION_180 = 2
    ROTATION_270 = 3

class SurfaceView: pass
class TextureView: pass

class View(metaclass=_ViewMeta):
    VISIBLE = 0
    INVISIBLE = 4
    GONE = 8

class ViewGroup(View):
    pass
