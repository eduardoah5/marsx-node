# Building MarsX on WSL2 Ubuntu

This is the build used on the MSI laptop (8 GB RAM). The Namecoin Core
tree lives in `src/namecoin-core`. Run CMake from that directory, not
from the repository root.

Expect about 10–15 GB of free disk and 30–60 minutes for a first build
with `-j2`.

## Install Ubuntu

From Windows PowerShell:

```
wsl --install -d Ubuntu
```

Open the Ubuntu shell for the rest of these steps.

## Packages

```
sudo apt update
sudo apt install build-essential cmake pkgconf python3 libevent-dev libboost-dev libsqlite3-dev capnproto libcapnp-dev
```

`capnproto` and `libcapnp-dev` are required. The default CMake
configuration builds the IPC library (`ENABLE_IPC` is on) and the
configure step stops if Cap'n Proto is missing.

Qt 6 is only needed for the GUI (`marsx-qt`). Skip it for a headless
node:

```
sudo apt install qt6-base-dev qt6-tools-dev qt6-l10n-tools libqrencode-dev
```

Configure a headless build with `-DBUILD_GUI=OFF` if the Qt packages
are not installed.

## Build

```
cd src/namecoin-core
cmake -B build
cmake --build build -j2
```

`-j2` keeps the 8 GB machine from running out of memory during the
link. Machines with more RAM can raise the job count.

The node binary is `build/bin/marsxd`. Unit tests are
`build/bin/test_marsx`.

## Notes

- The `c++` compiler must be `g++`. A `c++` that points at Clang fails
  to link `libstdc++`.
- `build/` is gitignored.
- A first configure compiles the Cap'n Proto schemas. Later builds reuse
  them unless `src/ipc/capnp` changes.
