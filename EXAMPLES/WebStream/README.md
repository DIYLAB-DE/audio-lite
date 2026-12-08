# WebStream

[All examples](../README.md) · [Home](../../README.md) · [Getting started](../../docs/GETTING_STARTED.md) · [API](../../docs/API.md)

Play a direct HTTP/HTTPS audio URL over Wi-Fi on an ESP32-S3 with PSRAM and external I2S audio hardware.

## Configure and build

Copy [config.example.h](include/config.example.h) to `include/config.local.h`, then set:

| Setting | Meaning |
| --- | --- |
| `I2S_BCLK`, `I2S_LRC`, `I2S_DOUT` | GPIOs wired to the DAC/amplifier's bit clock, word select and data input. |
| `I2S_MCLK` | Optional master clock. Leave `-1` if unused. |
| `WIFI_SSID`, `WIFI_PASSWORD` | Your Wi-Fi credentials. Keep them in the ignored local file. |
| `STREAM_URL` | A direct supported audio stream, not a station's HTML webpage. |
| `NTP_SERVER` | A reachable time server. |
| `VOLUME` | Initial 0–21 volume. The example starts at 5. |

Review [platformio.ini](platformio.ini) for your board's flash and PSRAM configuration. From the repository root:

```sh
pio run -d EXAMPLES/WebStream
```

The library dependency points to the checkout two directories above. This uses the current checkout. Check out `v0.4.1` to build the fixed release.

## Behavior

Setup waits at most 20 seconds for Wi-Fi and 15 seconds for time synchronization. It synchronizes time even for HTTP because a server may redirect to HTTPS. TLS uses the framework certificate bundle. No insecure certificate bypass is provided.

After successful I2S initialization, the example sets volume and opens the URL. `loop()` continues servicing the library and yields one RTOS tick. Setup failures print a short message and require configuration correction and restart. There is no automatic reconnection policy.

Serial messages use the application task. The required visualizer callback is empty and never logs. A successful connection or build does not establish that the selected stream can be decoded or heard on your hardware.
