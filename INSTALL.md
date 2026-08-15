# Installing MuketteX

## Requirements

- CMake 3.16 or newer;
- a C11 compiler;
- a POSIX-compatible system with a terminal and terminfo database.

md4c, Termbox 2, and Klib are vendored under `third_party`; no separate
installation is required.

## Build

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

The executable is produced at:

```text
build/mukettex
```

Verify the build:

```sh
build/mukettex -h
printf '# MuketteX\n\nBuild successful.\n' | build/mukettex -p
```

## Install

Install using CMake's default prefix:

```sh
cmake --install build
```

Select an explicit prefix:

```sh
cmake -S . -B build \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$HOME/.local"
cmake --build build --parallel
cmake --install build
```

Ensure the selected binary directory is in `PATH`. For the example above:

```sh
export PATH="$HOME/.local/bin:$PATH"
```

System-wide installation may require appropriate permissions:

```sh
cmake --install build --prefix /usr/local
```

## Uninstall

CMake records installed paths in `build/install_manifest.txt`. Remove those
paths with the package manager or filesystem tooling appropriate to the
installation prefix.

## Development Build

```sh
cmake -S . -B build-debug -DCMAKE_BUILD_TYPE=Debug
cmake --build build-debug --parallel
```

Warnings are enabled for GCC and Clang:

```text
-Wall -Wextra -Wpedantic
```

## Clean Build

Build output is isolated from the source tree. Remove the selected build
directory and configure again:

```sh
rm -rf build
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

