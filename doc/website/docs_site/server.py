# SPDX-License-Identifier: MIT
"""
Build or serve the documentation site with Zensical.

Both commands first prepare the pages (staging.py). "serve" then prepares every
edit again while Zensical serves the site, so the preview updates without a restart.
"""

import importlib
import logging
import os
import subprocess
import sys
import time
from . import labels, nav, repo, staging, transforms

# How often "serve" checks for changed files, in seconds.
POLL_INTERVAL = 1.0
PACKAGE_DIR = os.path.dirname(os.path.abspath(__file__))

def build(strict):
  """Prepare the documentation and build the static site; returns Zensical's exit code."""
  staging.prepare()
  return subprocess.call(_zensical("build", *(["--strict"] if strict else [])), cwd=repo.REPO_ROOT)

def serve(addr):
  """Prepare and serve the documentation, preparing every change again until interrupted."""
  state = staging.prepare()
  server = subprocess.Popen(_zensical("serve", "-a", addr), cwd=repo.REPO_ROOT)
  code_mtime = _code_mtime()
  code = 0
  try:
    while server.poll() is None:
      time.sleep(POLL_INTERVAL)
      try:
        # Reload edited docs_site modules and prepare everything again
        # (edits to server.py itself need a restart).
        if _code_mtime() != code_mtime:
          code_mtime = _code_mtime()
          for module in (repo, nav, transforms, labels, staging):
            importlib.reload(module)
          state = {}
        state = staging.sync(state)
      except Exception:  # keep serving if a document or an edit to docs_site is broken
        logging.exception("Could not prepare the documentation")
    code = server.returncode  # Zensical stopped by itself, e.g. port in use
  except KeyboardInterrupt:
    pass
  finally:
    server.terminate()
    server.wait()
  return code

def _zensical(command, *args):
  """Command line of Zensical, run with the same Python as run.py."""
  return [sys.executable, "-m", "zensical", command, "-f", staging.CONFIG_FILE, *args]

def _code_mtime():
  """Latest modification time of the docs_site modules."""
  return max(os.path.getmtime(os.path.join(PACKAGE_DIR, f)) for f in os.listdir(PACKAGE_DIR) if f.endswith(".py"))
