# Event stream

[Back to the front page](../readme.md)

The daemon pushes events to any TCP client as newline delimited JSON (default port
14025, config keys `eventport`/`eventbind`, see [example.cfg](../example.cfg)).  Try it with
`nc 127.0.0.1 14025`:

```
{"event":"newBlock","height":23843354,"blocksBehind":1}
{"event":"assetTransfer","assetIds":["La6xk..."],"txid":"d44d...","height":23843354}
{"event":"balanceChanged","addresses":["dgb1q..."],"txid":"d44d...","height":23843354}
```

Event types: `newBlock` (near chain tip only), `assetIssued`, `assetTransfer`,
`assetBurn` and `balanceChanged`.  Writes never block the daemon — clients that fall
behind are disconnected, so treat the stream as a wake-up signal and re-query the RPC
api for authoritative state.  The stream has no authentication and therefore only
listens on localhost unless you explicitly set `eventbind`.
