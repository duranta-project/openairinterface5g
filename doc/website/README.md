<!-- SPDX-License-Identifier: CC-BY-4.0 -->

# openairinterface5g documentation website

This directory contains the tooling for building and maintaining a unified,
searchable website for the openairinterface5g documentation. The site is built
with [Zensical](https://zensical.org/).

The source documentation remains in its original locations: Markdown pages under
`doc/` and README files throughout the repository (for example, `radio/`,
`common/`, and `openair1/`). Before each build, these files are collected,
adapted for the website, and organized into a navigation structure generated
from [`doc/README.md`](../README.md).

The build process never modifies the original documentation. This keeps the
source files fully compatible with GitHub rendering and allows the same content
to be maintained independently of the website.

## Prerequisites

Make sure the following tools are installed:

- [Python 3.11 or later](https://www.python.org/downloads/)
- [pip](https://pypi.org/project/pip/)
- [Git](https://git-scm.com/) and a local clone of the repository. Git is
  required to discover and collect the documentation files.

## Virtual environment (optional)

Using a Python virtual environment is recommended to keep the website
dependencies isolated from your system-wide Python installation.

From the repository root, create and activate a virtual environment:

```bash
python3 -m venv .venv
source .venv/bin/activate
```

Once activated, all commands in this guide will use the virtual environment.
To leave it when you are finished, run:

```bash
deactivate
```

## Project structure

```text
.
├── zensical.toml                                     # Site configuration
└── doc/
    └── website/
        ├── README.md                                 # Setup and usage guide
        ├── requirements.txt                          # Python dependencies
        ├── run.py                                    # Command line
        ├── docs_site/                                # Website build logic
        │   ├── __init__.py                           # Module overview
        │   ├── repo.py                               # Paths and file list
        │   ├── nav.py                                # Site navigation
        │   ├── transforms.py                         # Page transformations
        │   ├── labels.py                             # GitHub label pills
        │   ├── staging.py                            # Page preparation
        │   └── server.py                             # Runs Zensical
        └── overrides/                                # Theme customizations
            ├── assets/stylesheets/duranta-theme.css  # Colors and layout
            └── partials/copyright.html               # Footer
```

All Markdown files and supported images in the repository are included in the
website, except those in hidden directories such as `.github/`, which hold tool
configuration rather than documentation.

Links to other repository files, including source code and configuration files,
point to their corresponding locations on GitHub.

> [!NOTE]
> All generated files are written to `build/`, which is excluded from Git:
>
> - `build/docs-src/` contains the adapted documentation pages.
> - `build/website/` contains the generated static website.
>
> Always edit the original source files. Generated copies are temporary and are
> overwritten during each build.

## Quick start

### 1. Install dependencies

From the repository root, install the required Python packages:

```bash
pip install -r doc/website/requirements.txt
```

### 2. Start the local development server

To preview the website locally, run:

```bash
python3 doc/website/run.py serve
```

The development server watches for file changes and automatically refreshes
the site.

Open [http://127.0.0.1:8000/](http://127.0.0.1:8000/) in your browser.

To use a different port, specify the address with `-a`. For example, to use
port `8005`:

```bash
python3 doc/website/run.py serve -a 127.0.0.1:8005
```

### 3. Build the static website

To build the static website, run:

```bash
python3 doc/website/run.py build
```

The generated website is written to `build/website/`.

To preview the generated files, start a simple HTTP server:

```bash
python3 -m http.server 8000 --directory build/website
```

Then open [http://127.0.0.1:8000/](http://127.0.0.1:8000/) in your browser.

### 4. Check with a strict build

Before submitting a pull request, run the build in strict mode:

```bash
python3 doc/website/run.py build --strict
```

Strict mode treats warnings as errors and fails the build if it detects issues
such as links to missing files or non-existent page sections (for example,
`page.md#section`).

This helps identify broken documentation links before changes are merged and
makes strict mode suitable for automated CI checks.

In contrast, `serve` reports these warnings without stopping the development
server.

For a complete list of available commands and options, run:

```bash
python3 doc/website/run.py --help
```

## Troubleshooting

- **`Address already in use`**: The requested port is already occupied by
  another process. Choose a different port using `-a 127.0.0.1:<port>`.

- **`ModuleNotFoundError`** (for example, `No module named 'zensical'`): The
  required dependencies are not installed in the active Python environment.
  Activate your virtual environment, if applicable, and install the
  dependencies as described in [Quick start](#quick-start).

- **`No module named 'tomllib'`**: The Python interpreter is older than version
  3.11. Install Python 3.11 or later and rerun the commands.

- **`Could not fetch GitHub label colors`**: This message is non-critical. It
  typically occurs when running offline or when the GitHub API rate limit has
  been reached. In this case, label pills (for example, those in
  `doc/TESTBenches.md`) use cached colors from `build/website-cache/`, falling
  back to a default color when no cached value is available.

  To increase the GitHub API rate limit, provide a personal access token
  through the `GITHUB_TOKEN` environment variable:

  ```bash
  GITHUB_TOKEN=<token> python3 doc/website/run.py serve
  ```
