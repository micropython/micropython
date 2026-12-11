include("$(PORT_DIR)/boards/manifest.py")
# Omit TaskGroup to save flash.
include("$(MPY_DIR)/extmod/asyncio", taskgroup=False)
