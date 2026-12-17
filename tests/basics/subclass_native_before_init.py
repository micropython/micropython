# Test using an instance of a native subclass before super().__init__() is called,
# when the native base object hasn't been created yet.


class S(str):
    def __init__(self):
        try:
            bytes(self, "utf-8")
        except TypeError:
            print("TypeError")


S()
