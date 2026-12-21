# SPDX-License-Identifier: MIT
"""Repository paths and settings, and helpers shared by the other modules."""

import os
import posixpath
import re
import subprocess

# Repository root (this file is in doc/website/docs_site/).
REPO_ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
# Page whose headings and links define the navigation bar.
NAV_SOURCE = "doc/README.md"
# Branch of the GitHub links to files not on the site (sources, configs, ...).
BRANCH = "develop"
# Files published on the site: pages and images (tuples, for str.endswith()).
# Markdown links to other files point to GitHub instead (transforms.py).
PAGE_EXT = (".md",)
# Image formats all major browsers display.
ASSET_EXT = (".apng", ".avif", ".bmp", ".gif", ".ico", ".jpeg", ".jpg", ".png", ".svg", ".webp")

# Markdown inline link or image: groups are ("!" for images, text, target).
LINK_RE = re.compile(r"(!?)\[([^\]]*)\]\(([^)\s]+)\)")

def tracked_files():
  """
  Repo-relative paths of the pages and images to publish.

  Includes new uncommitted files (unless git-ignored) and skips deleted ones, so
  the preview shows local edits. Files in hidden directories (e.g. .github/) are skipped.
  """
  cmd = ["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard"]
  out = subprocess.run(cmd, cwd=REPO_ROOT, check=True, capture_output=True, text=True).stdout
  files = sorted(set(out.split("\0")))
  return [
    f for f in files
    if f.lower().endswith(PAGE_EXT + ASSET_EXT)
    and not any(part.startswith(".") for part in f.split("/")[:-1])
    and os.path.isfile(os.path.join(REPO_ROOT, f))
  ]

def is_external(target):
  """True for links not resolved in the repository: URLs (http:, mailto:, ...), anchors, absolute paths."""
  return bool(re.match(r"^[a-z][a-z0-9+.-]*:", target, re.I)) or target.startswith(("#", "/"))

def resolve(base_file, target):
  """Resolve a relative link target found in base_file to a repo-relative path (anchor removed)."""
  path = target.split("#", 1)[0]
  return posixpath.normpath(posixpath.join(posixpath.dirname(base_file), path))

def strip_md(text):
  """Plain text of inline Markdown: keep link text, drop backticks and **, __, * emphasis markers."""
  text = LINK_RE.sub(r"\2", text).replace("`", "")
  return re.sub(r"(\*\*|__|\*)(.+?)\1", r"\2", text).strip()
