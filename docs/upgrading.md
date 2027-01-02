# Upgrading DigiAsset Core

[Back to the front page](../readme.md)

## Upgrading to 1.0.0

**1.0.0 is withdrawn, so please wait for the new version before upgrading.** Watch
[the announcement](https://github.com/DigiAsset-Core/DigiAsset_Core/issues/38) for news.

**Upgrade every node before block 24,900,000 (around 11 January 2027).**  Stricter asset rules start
at that block.  A node still on an older version can record different balances from then on.

1.0.0 also corrects asset units that were created by invalid transactions from block 24,782,330 on.
The first start after upgrading checks for this:

- **A node that kept its history** re-reads those blocks by itself.  There is nothing to do.
- **A pruned node can't.**  It logs a `CRITICAL` message asking for a resync, on every start until it
  is done.  With the default `pruneage` a node keeps about a day of history, so expect this if yours
  was already synced past that block.

To resync, stop the daemon, rename `chain.db` (and `chain.db-wal` and `chain.db-shm` if they are
there), and start it again.  It rebuilds from the DigiByte blockchain, and balances are incomplete
until it finishes.  This does not touch your DigiByte wallet.  Leave `config.cfg` and `local.db`
where they are.  Delete the renamed files once the new sync is done.

**Upgrade DigiByte Core to 9.26.7 or newer first** if yours is older.  The daemon will not start with
an older one.

**Put `verifydatabasewrite=0` in `config.cfg` before you start the resync.**  The default is `1`, and
[example.cfg](../example.cfg) estimates 10 days for a full sync that way against 1 day with `0`.  Start
early enough to finish before block 24,900,000: on a slow or busy computer it can take more than a week.

## Upgrading a release download

Stop the daemon, replace the program with the new version, and start it from the same folder.

## Upgrading a source build

```bash
cd DigiAsset_Core/bin
./digiasset_core-cli shutdown
sudo systemctl stop digiasset_core.service
cd ..
git pull
git submodule update --init --recursive
cd build
cmake ..
cmake --build . -j$(nproc)
cd ../bin
sudo systemctl start digiasset_core.service
```
