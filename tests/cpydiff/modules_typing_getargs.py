"""
categories: Modules,typing
description: ``get_args()`` function not fully implemented.
cause: MicroPython does not implement all typing features
workaround: None
"""

from typing import Dict, get_args

# partial implementation of get_args
x = get_args(Dict[str, int])
assert x == (str, int), f"expected (str, int) but got {x}"
