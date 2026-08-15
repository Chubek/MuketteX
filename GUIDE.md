# MuketteX Guide

MuketteX renders Markdown as styled terminal text. It accepts a file,
standard input, or an explicit `-` standard-input operand.

## Usage

```text
mukettex [-p] [-w width] [file|-]
mukettex -h
```

Open a file:

```sh
mukettex README.md
```

Read standard input:

```sh
cat README.md | mukettex
mukettex < README.md
cat README.md | mukettex -
```

If standard output is a terminal, MuketteX opens the interactive pager. If
standard output is redirected or piped, it emits plain formatted text.

```sh
mukettex README.md > README.txt
cat README.md | mukettex | less
```

## Options

| Option | Effect |
|---|---|
| `-h` | Print command usage and exit. |
| `-p` | Force plain, non-interactive output. |
| `-w width` | Set plain-output layout width; valid range: 1–10000 cells. |

Examples:

```sh
mukettex -p -w 100 README.md
cat README.md | mukettex -p -w 72
```

## Pager Controls

| Key | Action |
|---|---|
| `q`, `Q`, `Esc` | Quit. |
| `j`, `Down`, `Enter` | Scroll down one line. |
| `k`, `Up` | Scroll up one line. |
| `d`, `Ctrl+D`, `Page Down`, `Space` | Scroll down one page. |
| `u`, `Ctrl+U`, `Page Up`, `b` | Scroll up one page. |
| `g`, `Home` | Move to the top. |
| `G`, `End` | Move to the bottom. |
| `h`, `Left` | Scroll unwrapped content left. |
| `l`, `Right` | Scroll unwrapped content right. |
| `w` | Toggle fenced-code wrapping and relayout. |
| `?` | Show the key reference. |
| `Ctrl+L` | Invalidate and redraw the terminal. |
| Mouse wheel | Scroll three lines. |

Terminal resize events trigger complete Markdown relayout at the new width.

## Rendering

### Blocks

- paragraphs wrap at word boundaries;
- headings use level-dependent color, weight, and underline;
- block quotes use nested `│` gutters;
- ordered and unordered lists use hanging indentation;
- task lists render `[ ]` and `[x]` markers;
- horizontal rules fill the content width;
- fenced and indented code preserve whitespace;
- tables use measured fixed-width columns and alignment metadata;
- raw HTML is displayed as literal, dimmed text.

### Inline Content

| Markdown | Terminal rendering |
|---|---|
| emphasis | Italic attribute. |
| strong emphasis | Bold attribute. |
| links | Cyan and underlined text. |
| inline code | Green text with code background. |
| deletion | Strikeout where supported; dim fallback otherwise. |
| images | `[image: alt text]`. |
| HTML entities | Decoded Unicode codepoints. |

Nested inline styles compose. Unknown or invalid Unicode input is rendered
with the Unicode replacement character.

## Wide Content

Tables and unwrapped code blocks retain their logical width. Use `h`, `l`, or
the arrow keys to move horizontally. The status bar indicates horizontal
scroll mode.

Press `w` to wrap fenced code at the current terminal width. Tables remain
fixed-width to preserve column alignment.

## Plain Output

Plain mode uses the same parser and layout engine but omits terminal color and
attribute encoding:

```sh
mukettex -p README.md
```

Plain mode is also selected automatically when standard output is not a
terminal. The default plain layout width is 80 cells; override it with `-w`.

## Exit Status

- `0`: successful parse and output;
- nonzero: invalid arguments, input failure, parse/layout failure, output
  failure, or terminal initialization failure.

