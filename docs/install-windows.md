# Install on Windows

[Back to the front page](../readme.md)

**Just want to run a node on Windows?**  [DigiAsset for Windows](https://github.com/chopperbriano/DigiAssetWindows)
is a separate project that installs everything for you: DigiByte Core, IPFS and the node.  This page is for
running or building DigiAsset Core itself.
The daemon (`digiasset_core.exe`) and the GUI (`digiasset_core-qt.exe`) build natively on
Windows with Visual Studio and vcpkg.  The CLI and web server do not yet — if you need those
on Windows, use [WSL2](https://learn.microsoft.com/en-us/windows/wsl/install) with
Ubuntu 22.04 and follow the [Ubuntu instructions](install-ubuntu.md) inside WSL.

To use the prebuilt version instead see [Download](../readme.md#download).

To build natively you need [Visual Studio 2022](https://visualstudio.microsoft.com/)
(with the "Desktop development with C++" workload), [git](https://git-scm.com/), and
[CMake](https://cmake.org/).  Then from a "x64 Native Tools Command Prompt":

```bat
git clone -b master --recursive https://github.com/DigiAsset-Core/DigiAsset_Core.git
cd DigiAsset_Core

rem Get vcpkg.  The next step uses it to build the dependencies listed in vcpkg.json,
rem which takes a while the first time.
git clone https://github.com/microsoft/vcpkg.git
vcpkg\bootstrap-vcpkg.bat

rem Configure and build the daemon
cmake -B build -A x64 ^
    -DCMAKE_TOOLCHAIN_FILE=vcpkg\scripts\buildsystems\vcpkg.cmake ^
    -DVCPKG_TARGET_TRIPLET=x64-windows ^
    -DBUILD_TEST=OFF -DBUILD_CLI=OFF -DBUILD_WEB=OFF -DBUILD_QT=OFF
cmake --build build --config Release
```

The binary is written to `bin\Release\digiasset_core.exe`.

To build the GUI as well, install Qt 6.8 or newer (MSVC 2022 64-bit, with Qt Charts) and
configure with `-DBUILD_QT=ON -DCMAKE_PREFIX_PATH=C:\Qt\6.8.3\msvc2022_64`, adjusted to where
Qt is installed.

You will also need a DigiByte Core node (v9.26.7) and an
[IPFS (kubo)](https://docs.ipfs.tech/install/) node running, the same as on other platforms.

Next: [set up DigiAsset Core](configuration.md).
