"""Disposable workspaces owned by AE tests or a local source rebuild."""
import os
from pathlib import Path
from shutil import rmtree
from tempfile import TemporaryDirectory
from time import sleep

from .ae_catalog.clips import check, plain


class ScratchDirectory(TemporaryDirectory):
    """Retry Windows pending unlinks only for the temporary tree we created."""

    def __init__(self, *, prefix, dir=None):
        super().__init__(prefix=prefix, dir=dir)
        root = Path(self.name)
        self._location = root.resolve(strict=True)
        self._identity = plain(root)

    def cleanup(self):
        for attempt in range(4):
            root = Path(self.name)
            try:
                current = plain(root)
            except FileNotFoundError:
                return
            check(root.resolve(strict=True) == self._location and os.path.samestat(self._identity, current),
                  "scratch_replaced")
            try:
                if not attempt:
                    super().cleanup()
                else:
                    # Python 3.8 detaches the finalizer before its first cleanup attempt.
                    rmtree(root)
                return
            except OSError as exc:
                # A directory may still list an entry that Windows has just
                # unlinked. Retry the full scan only after rechecking the root.
                code = getattr(exc, "winerror", None)
                vanished = isinstance(exc, FileNotFoundError) and code in (2, 3)
                if attempt == 3 or (code != 145 and not vanished):
                    raise
                sleep(0.05 * (2 ** attempt))
