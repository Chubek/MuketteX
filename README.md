# MuketteX

MuketteX is a terminal Markdown pager. It parses CommonMark and GitHub-style
extensions with [md4c](third_party/md4c), lays the document out as styled
terminal cells, and renders the visible page with
[Termbox 2](third_party/termbox2).

It accepts Markdown from a file or standard input:

```sh
mukettex README.md
cat README.md | mukettex
mukettex < README.md
```

When standard output is not a terminal, MuketteX automatically emits plain
formatted text instead of opening the interactive pager.

## Features

- Unicode-aware text layout and word wrapping;
- headings, paragraphs, horizontal rules, and hard line breaks;
- nested block quotes and ordered, unordered, and task lists;
- bold, italic, deletion, links, inline code, and decoded HTML entities;
- fixed-column tables with left, center, and right alignment;
- whitespace-preserving fenced and indented code blocks;
- vertical and horizontal scrolling;
- terminal resize reflow;
- file, redirected-input, and piped-input operation;
- plain-output mode for scripts and pipelines.

## Build

Requirements:

- CMake 3.16 or newer;
- a C11 compiler;
- a POSIX-compatible system with a terminal and terminfo database.

All library dependencies are vendored under `third_party`.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

Run the resulting executable:

```sh
build/mukettex README.md
```

Install it:

```sh
cmake --install build
```

See [INSTALL.md](INSTALL.md) for build variants, installation prefixes, and
development builds.

## Usage

```text
mukettex [-p] [-w width] [file|-]
mukettex -h
```

| Option | Description |
|---|---|
| `-h` | Print usage and exit. |
| `-p` | Force plain, non-interactive output. |
| `-w width` | Set plain-output width to 1–10000 terminal cells. |

Examples:

```sh
# Interactive file pager
mukettex document.md

# Interactive pager reading a pipeline
generate-markdown | mukettex

# Explicit standard-input operand
cat document.md | mukettex -

# Deterministic plain output
mukettex -p -w 100 document.md
```

## Controls

| Key | Action |
|---|---|
| `q`, `Q`, `Esc` | Quit |
| `j`, `Down`, `Enter` | Scroll down one line |
| `k`, `Up` | Scroll up one line |
| `d`, `Ctrl+D`, `Page Down`, `Space` | Page down |
| `u`, `Ctrl+U`, `Page Up`, `b` | Page up |
| `g`, `Home` | Move to the top |
| `G`, `End` | Move to the bottom |
| `h`, `Left` | Scroll wide content left |
| `l`, `Right` | Scroll wide content right |
| `w` | Toggle code-block wrapping |
| `?` | Show the key reference |
| `Ctrl+L` | Redraw |

Mouse-wheel scrolling is supported when reported by the terminal.

See [GUIDE.md](GUIDE.md) for detailed rendering behavior and pager operation.

## Architecture

MuketteX uses a three-stage rendering pipeline:

1. **Parse** — md4c emits block, span, and text callbacks.
2. **Layout** — callbacks produce a line-oriented buffer of Unicode cells,
   colors, and attributes at the current terminal width.
3. **Paint** — Termbox draws the visible window; scrolling changes the
   viewport, while resize events trigger relayout.

The implementation is divided into:

| Path | Responsibility |
|---|---|
| `src/mukettex.c` | CLI, input loading, and output-mode selection |
| `src/parsing_routines.c` | Markdown parsing and terminal-cell layout |
| `src/terminal_routines.c` | Painting, input events, and viewport state |
| `src/mukettex.h` | Shared document and rendering interfaces |

## Dependencies

- [md4c](third_party/md4c) — CommonMark parser;
- [Termbox 2](third_party/termbox2) — terminal input and rendering;
- [Klib](third_party/klib) — lightweight container primitives.

The vendored dependencies retain their respective licenses.

## License

MuketteX is distributed under the terms of the [MIT License](LICENSE).
