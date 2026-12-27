# Install on Ubuntu

[Back to the front page](../readme.md)

You need DigiByte Core and IPFS whichever way you get DigiAsset Core.  If you use a
[ready to run package](../readme.md#download), skip "Install dependencies", "Update cmake" and "Build
DigiAsset Core".
Tested on Ubuntu 22.04 LTS.  Ubuntu 20.04 works for the main app but the google tests don't
compile there.

## Increase swap size (low RAM machines only)

DigiByte Core can crash during sync on machines with little RAM.  If your machine has less
than 8GB, increase swap to 8GB:

```bash
sudo swapoff /swap.img
sudo dd if=/dev/zero bs=1M count=8192 oflag=append conv=notrunc of=/swapfile
sudo mkswap /swapfile
sudo swapon /swapfile
sudo swapon --show
sudo nano /etc/fstab
```

Place the following at the end.  If swap.img is already there, replace it.

```
/swapfile       none    swap    sw      0       0
```

## Install DigiByte

```bash
wget https://github.com/DigiByte-Core/digibyte/releases/download/v9.26.7/digibyte-9.26.7-x86_64-linux-gnu.tar.gz
tar -xf digibyte-9.26.7-x86_64-linux-gnu.tar.gz
rm digibyte-9.26.7-x86_64-linux-gnu.tar.gz
mkdir .digibyte
nano .digibyte/digibyte.conf
```

```
rpcuser=<choose-a-user-name>
rpcpassword=<choose-a-long-password>
rpcbind=127.0.0.1
rpcport=14022
whitelist=127.0.0.1
rpcallowip=127.0.0.1
listen=1
server=1
txindex=1
addnode=191.81.59.115
addnode=175.45.182.173
addnode=45.76.235.153
addnode=24.74.186.115
addnode=24.101.88.154
addnode=8.214.25.169
addnode=47.75.38.245
```

To run DigiByte at boot:

```bash
sudo nano /etc/systemd/system/digibyted.service
```

```
[Unit]
Description=DigiByte's distributed currency daemon
After=network.target

[Service]
User=<your-username>
Group=<your-username>

Type=forking
PIDFile=/home/<your-username>/.digibyte/digibyted.pid
ExecStart=/home/<your-username>/digibyte-9.26.7/bin/digibyted -daemon -pid=/home/<your-username>/.digibyte/digibyted.pid \
-conf=/home/<your-username>/.digibyte/digibyte.conf -datadir=/home/<your-username>/.digibyte

Restart=always
PrivateTmp=true
TimeoutStopSec=60s
TimeoutStartSec=2s
StartLimitInterval=120s
StartLimitBurst=5

[Install]
WantedBy=multi-user.target
```

Replace `<your-username>` with your own user name.

Enable and start the service

```bash
sudo systemctl enable digibyted.service
sudo systemctl start digibyted.service
```

## Install dependencies

```bash
sudo apt update
sudo apt upgrade
sudo apt-get install cmake libcurl4-openssl-dev libjsoncpp-dev golang-go libjsonrpccpp-dev libjsonrpccpp-tools libsqlite3-dev build-essential pkg-config zip unzip libssl-dev
sudo apt install libboost-all-dev
```

If you want to build the GUI also install Qt:

```bash
sudo apt-get install qtbase5-dev libqt5charts5-dev
```

## Update cmake

DigiAsset Core needs cmake 3.24 or newer.  Ubuntu 22.04 ships 3.22 so a manual install is
needed:

```bash
wget https://github.com/Kitware/CMake/releases/download/v3.27.7/cmake-3.27.7-linux-x86_64.sh
chmod +x cmake-3.27.7-linux-x86_64.sh
sudo ./cmake-3.27.7-linux-x86_64.sh --prefix=/usr/local
export PATH=/usr/local/cmake-3.27.7-linux-x86_64/bin:$PATH
nano ~/.bashrc
```

At the end of the file add:

```
export PATH=/usr/local/cmake-3.27.7-linux-x86_64/bin:$PATH
```

## Install IPFS

```bash
wget https://dist.ipfs.tech/kubo/v0.22.0/kubo_v0.22.0_linux-amd64.tar.gz
tar -xvzf kubo_v0.22.0_linux-amd64.tar.gz
cd kubo
sudo bash install.sh
ipfs init
ipfs daemon
```

This prints a lot.  Look for the line that says "RPC API server listening on".  It is usually port
5001; note it down if it is not.  Unless the machine has no screen, you can see IPFS at
http://localhost:5001/webui in your web browser.  Press Ctrl+C to stop the daemon.

To set IPFS to run on boot:

```bash
cd ~
sudo nano /etc/systemd/system/ipfs.service
```

Edit the file to look like this:

```
[Unit]
Description=IPFS Daemon
After=network.target

[Service]
ExecStart=/usr/local/bin/ipfs daemon
User=<your-username>
Restart=always

[Install]
WantedBy=multi-user.target
```

Replace `<your-username>` with your own user name.

```bash
sudo systemctl daemon-reload
sudo systemctl enable ipfs.service
sudo systemctl start ipfs.service
```

## Build DigiAsset Core

```bash
git clone -b master --recursive https://github.com/DigiAsset-Core/DigiAsset_Core.git
cd DigiAsset_Core
git submodule update --init --recursive
mkdir build
cd build
cmake ..
cmake --build . -j$(nproc)
cd ../bin
```

Notes:
* Binaries are placed in `DigiAsset_Core/bin/` automatically.
* If you don't want the GUI (or don't have Qt installed) add `-DBUILD_QT=OFF` to the first cmake command.
* To also build the test suite add `-DBUILD_TEST=ON`.
* Other options: `-DBUILD_CLI=OFF`, `-DBUILD_WEB=OFF`.

Next: [set up DigiAsset Core](configuration.md).
