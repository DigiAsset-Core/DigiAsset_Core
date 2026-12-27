# Set up DigiAsset Core

[Back to the front page](../readme.md)

## First run
The first time you run DigiAsset Core it will ask you several questions to set up your config file.  Run DigiAsset Core using

```bash
./digiasset_core
```

This creates `config.cfg` in the folder you run it from.  The wizard only asks for the basics; see
[example.cfg](../example.cfg) for every option.

If DigiByte Core has **more than one wallet loaded** it cannot tell which one you mean, and every
wallet command (issuing, sending, the PSP payout address) fails.  Name the one to use in config.cfg:

```
rpcwallet=<wallet name>
```

This is the same option name `digibyte-cli` uses, and it is only needed for multi wallet nodes -
with a single wallet loaded DigiAsset Core finds it on its own.

Once DigiAsset Core is running correctly, press Ctrl+C to stop it before you set it to run at boot.

## Run at boot (Linux)

These paths are for a source build.  For a package, use the folder you keep it in and its file name.

```bash
sudo nano /etc/systemd/system/digiasset_core.service
```

```
[Unit]
Description=DigiAsset Core
After=network.target digibyted.service

[Service]
User=<your-username>
Group=<your-username>

Type=simple
ExecStart=/home/<your-username>/DigiAsset_Core/bin/digiasset_core
WorkingDirectory=/home/<your-username>/DigiAsset_Core/bin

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
sudo systemctl enable digiasset_core.service
sudo systemctl start digiasset_core.service
```

## Stopping it

The daemon shuts down cleanly on `ctrl+c`, SIGTERM or the `shutdown` RPC method
(database flushed and closed before exit).
