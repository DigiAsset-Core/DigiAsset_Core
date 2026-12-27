<div align="center">

<img src="docs/images/logo.svg" alt="DigiAsset Core logo" width="96">

# DigiAsset Core

**Track, create and send DigiAssets on the DigiByte blockchain.**

[![Latest release](https://img.shields.io/github/v/release/DigiAsset-Core/DigiAsset_Core)](https://github.com/DigiAsset-Core/DigiAsset_Core/releases/latest)
[![Unit tests](https://github.com/DigiAsset-Core/DigiAsset_Core/actions/workflows/tests.yml/badge.svg?branch=master)](https://github.com/DigiAsset-Core/DigiAsset_Core/actions/workflows/tests.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)

[Download](#download) · [Get started](#get-started) · [Windows](#digiasset-for-windows) · [Documentation](#documentation) · [Upgrading](#upgrading-to-100) · [Get help](#help-and-contributing)

</div>

> [!IMPORTANT]
> **Upgrade every node to 1.0.0 before block 24,900,000, around 11 January 2027.** Many nodes need a full
> resync that can take more than a week, so start now. [What to do](https://github.com/DigiAsset-Core/DigiAsset_Core/issues/38) ·
> [Security advisory](https://github.com/DigiAsset-Core/DigiAsset_Core/security/advisories/GHSA-4j46-hmc6-g4qf)

DigiAsset Core is a node that runs beside DigiByte Core. It reads every DigiAsset transaction on the
blockchain and keeps track of who owns what.

- **Track** every asset, its holders and its history.
- **Create** assets with royalties, KYC, voting, expiry and other rules.
- **Send, burn and reissue** from your own DigiByte wallet.
- **Build on it** with a JSON-RPC API and a live event stream.

<p align="center">
  <img src="docs/images/balances.png" alt="Balances tab of the desktop app, listing four example assets" width="49%">
  <img src="docs/images/create-asset.png" alt="Create Asset tab of the desktop app" width="49%">
</p>
<p align="center"><sub>The desktop app, shown with example assets</sub></p>

## Download

| System | Node | Desktop app |
|---|---|---|
| **Windows** (64-bit) | [digiasset_core-windows-x64.zip](https://github.com/DigiAsset-Core/DigiAsset_Core/releases/latest/download/digiasset_core-windows-x64.zip) | [digiasset_core-qt-windows-x64.zip](https://github.com/DigiAsset-Core/DigiAsset_Core/releases/latest/download/digiasset_core-qt-windows-x64.zip) |
| **macOS** (Apple Silicon) | [digiasset_core-macos-arm64.zip](https://github.com/DigiAsset-Core/DigiAsset_Core/releases/latest/download/digiasset_core-macos-arm64.zip) | [digiasset_core-qt-macos-arm64.zip](https://github.com/DigiAsset-Core/DigiAsset_Core/releases/latest/download/digiasset_core-qt-macos-arm64.zip) |
| **Linux** (x86_64) | [digiasset_core-linux-x86_64.AppImage](https://github.com/DigiAsset-Core/DigiAsset_Core/releases/latest/download/digiasset_core-linux-x86_64.AppImage) | [digiasset_core-qt-linux-x86_64.AppImage](https://github.com/DigiAsset-Core/DigiAsset_Core/releases/latest/download/digiasset_core-qt-linux-x86_64.AppImage) |

The desktop app needs the node running. For an Intel Mac, the command line tool or the documentation
server, [build from source](#build-from-source).

<details>
<summary><b>First time opening it?</b> The files aren't signed, so your system may warn you.</summary>

Only continue if the file came from this page or the
[Releases page](https://github.com/DigiAsset-Core/DigiAsset_Core/releases).

- **Windows:** choose "More info", then "Run anyway".
- **macOS:** allow it under System Settings > Privacy & Security.
- **Linux:** make it executable with `chmod +x digiasset_core-linux-x86_64.AppImage`. AppImages need FUSE
  (`sudo apt install libfuse2`).

</details>

### DigiAsset for Windows

**On Windows and want the easy way?** [DigiAsset for Windows](https://github.com/chopperbriano/DigiAssetWindows)
is a separate project based on DigiAsset Core. One command installs DigiByte Core, IPFS and the node, starts
from a ready-made copy of the blockchain, and keeps itself updated.
**[Install DigiAsset for Windows](https://github.com/chopperbriano/DigiAssetWindows#quick-install-recommended)**

## Get started

**You need**

- [DigiByte Core 9.26.7](https://github.com/DigiByte-Core/digibyte/releases/tag/v9.26.7) or newer, with
  `txindex=1` and `server=1` in `digibyte.conf`. Older versions can be on the wrong chain, so the node won't
  start with them.
- [IPFS (Kubo)](https://docs.ipfs.tech/install/), which stores asset details such as names and images.
- About 100 GB of disk space.

**Then**

1. Install DigiByte Core and IPFS: [Ubuntu](docs/install-ubuntu.md) · [macOS](docs/install-macos.md) ·
   [Windows](docs/install-windows.md).
2. Put the node in its own folder and run it from there. It asks a few questions and saves your answers to
   `config.cfg` in that folder.
3. Let it sync. Balances are incomplete until it finishes.

More settings, several wallets and starting at boot: [Set up DigiAsset Core](docs/configuration.md).

## Upgrading to 1.0.0

Upgrade DigiByte Core to 9.26.7 first, then replace the program and start it from the same folder. If the log
shows a `CRITICAL` message asking for a resync, follow the [upgrade guide](docs/upgrading.md).

## Documentation

| Page | What it covers |
|---|---|
| [Set up DigiAsset Core](docs/configuration.md) | First run, wallets, starting at boot |
| [All settings](example.cfg) | Every option in `config.cfg` |
| [Upgrading](docs/upgrading.md) | Upgrades and resyncing |
| [Asset rules and burns](docs/asset-rules-and-burns.md) | How rules are enforced, and everything that can destroy an asset |
| [Event stream](docs/event-stream.md) | Live events for your own programs |

Every RPC method has its own page. Run `digiasset_core-web` from a source build and open
http://127.0.0.1:8090/.

> [!WARNING]
> A transaction that breaks an asset's rules destroys **every** asset in it, including your change. Send assets
> with DigiAsset Core's own commands, which check the rules first, and read
> [Asset rules and burns](docs/asset-rules-and-burns.md) before you build your own transactions.

### Using the API

The node answers JSON-RPC on port 14024. From a source build:

```bash
./digiasset_core-cli getwalletbalances
```

- **Try it first:** `issueasset`, `reissueasset`, `sendasset` and `burnasset` take a `dryrun` option that shows
  the full cost without sending anything.
- **Amounts** are never rounded. Send amounts longer than 15 digits as strings.
- **DigiByte commands:** methods the node doesn't know are passed on to DigiByte Core if your settings allow
  them.

## Build from source

You need CMake 3.24 or newer and a C++14 compiler, or C++17 for the desktop app. Full steps:
[Ubuntu](docs/install-ubuntu.md#build-digiasset-core) · [macOS](docs/install-macos.md#build-digiasset-core) ·
[Windows](docs/install-windows.md).

| Program | What it is |
|---|---|
| `digiasset_core` | The node |
| `digiasset_core-qt` | Desktop app |
| `digiasset_core-cli` | Command line tool |
| `digiasset_core-web` | Documentation server, on port 8090 |

## Help and contributing

- **Found a bug or stuck?** [Open an issue](https://github.com/DigiAsset-Core/DigiAsset_Core/issues) with the last
  few lines of your log. Remove any passwords first.
- **Found a security problem?** [Report it privately](https://github.com/DigiAsset-Core/DigiAsset_Core/security/advisories/new),
  not in an issue.
- **Sending a pull request?** Format your code with the `.clang-format` file. To run the tests, build with
  `-DBUILD_TEST=ON` and run `./Google_Tests_run` from `bin/`. Some tests need IPFS and DigiByte Core running.

## Credits

Created by Matthew Cornelisse ([mctrivia](https://github.com/mctrivia)). Maintained by
[chopperbriano](https://github.com/chopperbriano), [RenzoDD](https://github.com/RenzoDD) and
[saltedlolly](https://github.com/saltedlolly), with help from
[everyone who has contributed](https://github.com/DigiAsset-Core/DigiAsset_Core/graphs/contributors).

Major financial support: RevGenetics, [Longevity Supplements](https://www.RevGenetics.com).

Released under the [MIT License](LICENSE).
