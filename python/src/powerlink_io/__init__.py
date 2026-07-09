"""powerlink_io -- Python access to a B&R X20 BC8083 POWERLINK node.

The C daemon ``powerlinkd`` runs the real-time POWERLINK Managing Node and
publishes the process image to POSIX shared memory. This package attaches to
that shared memory and exposes a simple, safe API.
"""

from .api import PowerlinkIO, Status
from .shm import ShmError

__all__ = ["PowerlinkIO", "Status", "ShmError"]
__version__ = "0.1.0"
