# Install on macOS

[Back to the front page](../readme.md)

You need DigiByte Core and IPFS whichever way you get DigiAsset Core.  If you use a
[ready to run package](../readme.md#download) (Apple Silicon only), skip "Install dependencies" and
"Build DigiAsset Core".
Tested on macOS (Intel and Apple Silicon) with [Homebrew](https://brew.sh).

## Install DigiByte

Download DigiByte Core 9.26.7 for [Apple Silicon](https://github.com/DigiByte-Core/digibyte/releases/download/v9.26.7/digibyte-9.26.7-arm64-apple-darwin.zip)
or [Intel](https://github.com/DigiByte-Core/digibyte/releases/download/v9.26.7/digibyte-9.26.7-x86_64-apple-darwin.zip) and install it,
then create `~/Library/Application Support/DigiByte/digibyte.conf` with the same settings as
the [Ubuntu page](install-ubuntu.md#install-digibyte) (rpcuser, rpcpassword, rpcport=14022, txindex=1, server=1).

## Install dependencies

```bash
brew install cmake jsoncpp libjson-rpc-cpp openssl@3 curl sqlite boost
```

If you want to build the GUI also install Qt (Qt5 and Qt6 both work):

```bash
brew install qt
```

## Install IPFS

```bash
brew install ipfs
ipfs init
brew services start ipfs
```

## Build DigiAsset Core

```bash
git clone -b master --recursive https://github.com/DigiAsset-Core/DigiAsset_Core.git
cd DigiAsset_Core
git submodule update --init --recursive
mkdir build
cd build
cmake .. -DOPENSSL_ROOT_DIR=$(brew --prefix openssl@3)
cmake --build . -j$(sysctl -n hw.ncpu)
cd ../bin
```

The same `-DBUILD_QT=OFF`/`-DBUILD_TEST=ON` options as on the [Ubuntu page](install-ubuntu.md#build-digiasset-core) apply.

Next: [set up DigiAsset Core](configuration.md).
