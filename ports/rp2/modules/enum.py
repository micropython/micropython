# enum.py
# Enum implementation without metaclasses

# ==============================================================================
# Variable & Abbreviation Definitions:
# ==============================================================================
# Functions & Helper Methods:
#   _n(n)            -> capitalize: Uppercase first character of a string.
#   _new_inst(cls, t, *args) -> new_instance: Allocate Enum/IntEnum/StrEnum instance (CPython & MicroPython).
#   _c(cls, n, v, t) -> create_enum_item: Helper function to construct a typed enum instance.
#   _i()             -> items: Classmethod to initialize and return the __members__ dict.
#   _bc(f, n, *b, **kw) -> build_class: Hook for builtins.__build_class__ returning an initialized Enum container.
#   a(s, k, v)       -> __setattr__: Inner setter guard raising AttributeError on enum items.
#
# Helper Arguments & Local Variables:
#   e       - enum_item / base: Instance of an enum member (or base class/container in _bc).
#   n       - name: String representing the enum member key (e.g., "RED").
#   v       - value / member value: Value assigned to, searched within, or passed to lookup.
#   c       - class / item: Dynamically created Enum subclass via `type()`, or new member instance in `_c()`.
#   t       - value_type: Target constraint type (`int`, `str`, or `None` for generic Enum).
#   m       - members / member: The `__members__` dict (in `__getitem__`/`_lookup_member`) or member item (in `_i`).
#   d       - dict / mapping: Temporary dictionary for parsed enum members.
#   k, v    - key, value: Key-value pair during iteration over attributes or dictionaries.
#   i       - item: Individual enum member instance during iteration.
#   __members__ - Dictionary mapping enum member names to member instances.
#   s       - self (in `a()`) or `is_str` boolean flag (in `Enum.__new__`).
#   k, o    - key/attribute_name, other object (standard short parameters).
#   f       - function: The body function of the class being defined.
#   b       - bases: Tuple of base classes passed during class creation.
#   kw      - kwargs: Additional keyword arguments passed during class creation.
#   cls     - class object: Target class being created or initialized.
# ==============================================================================


def _n(n):
    # like str.capitalize()
    return n[0].upper() + n[1:]


def _new_inst(cls, t, *args):
    if t is None:
        return object.__new__(cls)
    if getattr(t, "__new__", None):
        return t.__new__(cls, *args)
    base, orig = (StrEnum if t is str else IntEnum), Enum.__new__
    del base.__new__, Enum.__new__
    try:
        return cls(*args)
    finally:
        base.__new__ = Enum.__new__ = orig


def _c(cls, n, v, t=None):
    # prevent modification of enum item attributes
    def a(s, k, v=None):
        raise AttributeError("cannot set attribute")

    # IntEnum / StrEnum type checks
    if t and not isinstance(v, t):
        raise TypeError(f"{_n(t.__name__)}Enum {n!r} must be {t.__name__}")

    c = _new_inst(cls, t, v)
    c.name, c.value, c.__setattr__ = n, v, a
    return c


class EnumMeta:
    pass


class Enum(EnumMeta):
    _v_t = None  # expected value type (int, str, or None)
    name = None

    def __new__(cls, value=None, names=None, *, start=1):
        # Functional API: dynamic creation of a new Enum container
        if value is not None and names is not None:
            # parse 'names' parameter into a key-value dictionary
            if isinstance(names, dict):
                d = names
            else:
                s = isinstance(names, str)
                # space or comma-separated string of names, or any other iterable
                names = names.replace(",", " ").split() if s else list(names)
                if names and isinstance(names[0], (list, tuple)):
                    # list/tuple of (name, value) pairs
                    d = dict(names)
                elif cls._v_t is str:
                    d = {k: k.lower() if s else k for k in names}
                else:
                    d = {k: v for v, k in enumerate(names, start=start)}

            # build a new Enum subclass and return its container instance
            d["__name__"] = value
            c = type(str(value), (cls,), d)
            c._i()
            return c()

        # lookup by value or name: Color(1) / Color("RED")
        if value is not None and cls not in (Enum, IntEnum, StrEnum):
            return cls._lookup_member(value)

        return _new_inst(cls, cls._v_t)

    def __delattr__(self, k):
        raise AttributeError("cannot delete attribute")

    def __len__(self):
        return len(type(self)._i()) if self.name is None else len(self.value)

    len = __len__

    def __getitem__(self, k):
        if self.name is not None:
            return self.value[k]
        m = type(self)._i()
        return list(m.values())[k] if isinstance(k, int) and not isinstance(k, bool) else m[k]

    def __call__(self, v=None):
        return (self if self.name is None else self.value) if v is None else type(self)._lookup_member(v)

    def __contains__(self, v):
        # container: lookup by value or name; member: check membership in value
        return any(e is v or e.value == v or e.name == v for e in type(self)._i().values()) if self.name is None else v in self.value

    def __iter__(self):
        return iter(type(self)._i().values()) if self.name is None else iter(self.value)

    def __str__(self):
        return f"<enum '{type(self).__name__}'>" if self.name is None else (str(self.value) if self._v_t else f"{type(self).__name__}.{self.name}")

    def __repr__(self):
        return f"<enum '{type(self).__name__}'>" if self.name is None else f"<{type(self).__name__}.{self.name}: {self.value!r}>"

    def __eq__(self, o):
        if self.name is None:
            cls = type(self)
            if isinstance(o, Enum) and o.name is None:
                o = type(o)
            return isinstance(o, type) and issubclass(o, Enum) and (cls is o or (cls.__name__ == o.__name__ and cls._i() == o._i()))
        if isinstance(o, Enum):
            return o.name is not None and (self is o or (type(self).__name__ == type(o).__name__ and self.name == o.name and self.value == o.value))
        return (self._v_t is None or isinstance(o, self._v_t)) and self.value == o

    @classmethod
    def _lookup_member(cls, v):
        if isinstance(v, cls) and v.name is not None:
            return v
        m = cls._i()
        if isinstance(v, str) and v in m:
            return m[v]
        for e in m.values():
            if e.value == v:
                return e
        raise ValueError(f"{v!r} is not a valid {cls.__name__}")

    @classmethod
    def dump(cls):
        d = {i.name: i.value for i in cls._i().values()}
        return f"{_n(cls._v_t.__name__) if cls._v_t else ''}Enum({cls.__name__!r}, {d!r})"

    @classmethod
    def _i(cls):
        # build and return the dict that maps member names to member instances
        if "__members__" not in cls.__dict__:
            for b in cls.__bases__:
                if issubclass(b, Enum) and b is not Enum and b._i():
                    raise TypeError(f"can't extend {b.__name__}")

            # convert raw class attributes into typed enum instances
            cls.__members__ = {}
            for k, v in list(cls.__dict__.items()):
                if k.startswith("_") or callable(v) or isinstance(v, (staticmethod, classmethod, property)):
                    continue
                if any(m.value == v for m in cls.__members__.values()):
                    raise ValueError(f"duplicate value {v!r} in {cls.__name__}")
                e = cls.__members__[k] = _c(cls, k, v, cls._v_t)
                setattr(cls, k, e)
        return cls.__members__


class IntEnum(int, Enum):
    _v_t = int
    __new__, __str__, __repr__, __eq__, __iter__ = Enum.__new__, Enum.__str__, Enum.__repr__, Enum.__eq__, Enum.__iter__


class StrEnum(str, Enum):
    _v_t = str
    __new__, __str__, __repr__, __eq__ = Enum.__new__, Enum.__str__, Enum.__repr__, Enum.__eq__
    __len__, __getitem__, __contains__, __iter__ = Enum.__len__, Enum.__getitem__, Enum.__contains__, Enum.__iter__


# install class-builder hook
import builtins

_orig = builtins.__build_class__


# def _build_class(function, name, *bases, **kwargs):
def _bc(f, n, *b, **kw):
    # when a base is an Enum instance (returned by cls()), extract its class
    cls = _orig(f, n, *(type(e) if isinstance(e, Enum) else e for e in b), **kw)
    if issubclass(cls, Enum) and cls is not Enum:
        cls._i()
        return cls()
    return cls


builtins.__build_class__ = _bc