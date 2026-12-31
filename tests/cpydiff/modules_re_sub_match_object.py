"""
categories: Modules,re
description: If the re.sub() replace argument is a function, each match object passed to that function is only useful before that function returns.
cause: MicroPython is optimised for code size and to minimise memory usage.
workaround: Don't store the match objects passed to the replace function. If necessary, store the result of methods called on the match object.
"""

import re

match_objs = []
matches = []


def sub_repl(m):
    match_objs.append(m)  # Doesn't work correctly in MicroPython
    matches.append(m.group(0))  # Use this approach instead
    return "after"


print(repr(re.sub("before", sub_repl, "value before")))
print(repr(match_objs[0].group(0)))
print(repr(matches[0]))
