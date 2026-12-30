# TaskGroup is loaded lazily, so constrained ports can omit it by passing
# taskgroup=False to include().
options.defaults(taskgroup=True)

# This list of package files doesn't include task.py because that's provided
# by the C module.
files = [
    "__init__.py",
    "core.py",
    "event.py",
    "funcs.py",
    "lock.py",
    "queue.py",
    "stream.py",
]
if options.taskgroup:
    files.append("taskgroup.py")

package(
    "asyncio",
    files,
    base_path="..",
    opt=3,
)

# Backwards-compatible uasyncio module.
module("uasyncio.py", opt=3)
