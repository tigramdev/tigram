"""Compatibility shim for org.telegram.messenger."""

class _NCMeta(type):
    def __getattr__(cls, name):
        if name.endswith("Delegate"):
            return type(name, (), {})
        return abs(hash(name)) % 100000

class NotificationCenter(metaclass=_NCMeta):
    starBalanceUpdated = 1001
    didReceiveNewMessages = 1002
    messagesDeleted = 1003
    updateInterfaces = 1004
    _instance = None

    class NotificationCenterDelegate:
        pass

    @classmethod
    def getInstance(cls, account=0):
        if cls._instance is None:
            cls._instance = cls()
        return cls._instance

    def postNotificationName(self, event_id, *args):
        import client_utils
        if event_id == self.starBalanceUpdated:
            client_utils.notify_star_balance_changed()

    def addObserver(self, observer, event_id):
        pass

    def removeObserver(self, observer, event_id):
        pass

class UserConfig:
    selectedAccount = 0
    @classmethod
    def getInstance(cls, account=0):
        return cls()
    def getClientUserId(self):
        return 0

class AndroidUtilities:
    density = 1.0
    @staticmethod
    def dp(v): return int(round(float(v) * AndroidUtilities.density))
    @staticmethod
    def dpf2(v): return float(v) * AndroidUtilities.density
    @staticmethod
    def runOnUIThread(fn, delay=0):
        import client_utils
        client_utils.run_on_ui_thread(fn, int(delay or 0))

class MessagesController:
    @classmethod
    def getInstance(cls, account=0): return cls()
    def getUser(self, uid): return None
    def getChat(self, cid): return None

class MediaController:
    @classmethod
    def getInstance(cls): return cls()
    def getPlayingMessageObject(self): return None

class UserObject:
    @staticmethod
    def getFirstName(user): return ""
    @staticmethod
    def isUserSelf(user): return False
