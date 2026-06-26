# ESP32-MQTT-TLS-SECURE — connect to an MQTT broker over TLS with a CA certificate

IoT example by [Fluidwire](https://fluidwire.com/).

The "do it properly" upgrade to [esp32-mqtt-publisher](https://github.com/fluidwire/esp32-mqtt-publisher): instead of a plaintext connection, the ESP32 connects to the broker over TLS on port 8883 and validates the broker's certificate against a CA you supply. Credentials and sensor readings are encrypted in transit, and the device refuses to talk to an imposter broker.

## What it does

- Connects to WiFi using credentials in `config.h`
- Syncs the clock over NTP — TLS certificate validation needs a real wall-clock time to check the cert's validity dates
- Opens a TLS connection to the MQTT broker on port 8883, validating the server certificate against `MQTT_CA_CERT`
- Reads a DHT22 every 30 s and publishes JSON: `{"temperature": 24.5, "humidity": 58.2}`
- Auto-reconnects WiFi and the TLS/MQTT session, printing the underlying TLS error if a handshake fails
- Derives a stable client id from the ESP32's factory MAC, so multiple boards don't collide

## Required hardware

- 1x ESP32 dev board (DevKitC, NodeMCU-32, WROOM, S3 — anything with WiFi)
- 1x DHT22 (AM2302) temperature/humidity sensor
- 1x 10 kΩ resistor (DATA-to-VCC pull-up)
- Jumper wires, breadboard

## Required libraries

Install via the Arduino IDE Library Manager (**Sketch → Include Library → Manage Libraries…**):

- **PubSubClient** by Nick O'Leary
- **DHT sensor library** by Adafruit
- **Adafruit Unified Sensor** by Adafruit (pulled in by DHT lib)

`WiFiClientSecure` and `WiFi` are built into the ESP32 Arduino core — no separate install. You do need the ESP32 core itself via **Boards Manager**: search for `esp32` by Espressif Systems.

## Wiring

| DHT22 pin | ESP32 pin                         |
|-----------|-----------------------------------|
| VCC (1)   | 3V3                               |
| DATA (2)  | GPIO4 (with 10 kΩ pull-up to 3V3) |
| NC (3)    | not connected                     |
| GND (4)   | GND                               |

The 10 kΩ pull-up on DATA is required. Some DHT22 breakout boards include it — check before adding your own.

## Setup

1. Copy `config.h.example` to `config.h`.
2. Edit `config.h` with your WiFi SSID/password and the broker host (default `test.mosquitto.org:8883`).
3. Paste your broker's **CA certificate** (PEM) into `MQTT_CA_CERT`. This is the CA that signed the broker's *server* certificate — not the server cert itself:
   - For a broker behind a real domain with a Let's Encrypt cert, use the **ISRG Root X1** root CA.
   - For `test.mosquitto.org`, download its CA from [test.mosquitto.org](https://test.mosquitto.org/) (the `mosquitto.org.crt` file).
   - For a self-signed broker, use the CA you created when you generated the broker cert.
4. In the Arduino IDE, select **Tools → Board → ESP32 Dev Module** (or your specific ESP32 board) and the correct COM port.
5. Click **Upload**.

## Expected output

Open **Tools → Serial Monitor**, baud rate **115200**:

```
WiFi: connecting to your-wifi-ssid .... OK, ip=192.168.1.42
Time: syncing via NTP ... OK, epoch=1782345678
MQTT/TLS: connecting to test.mosquitto.org:8883 as fluidwire_a1b2c3d4e5f6 ... OK (TLS handshake + auth)
publish fluidwire/sensors/dht22 -> {"temperature":24.5,"humidity":58.2}
```

Confirm the encrypted flow from a client that trusts the same broker:

```
mosquitto_sub -h test.mosquitto.org -p 8883 --cafile mosquitto.org.crt -t 'fluidwire/sensors/dht22' -v
```

## Troubleshooting

- **`FAIL rc=-2 tls="..."`** — the TLS handshake failed before MQTT even started. The two usual causes are a wrong/missing CA in `MQTT_CA_CERT`, or a clock that never synced (NTP blocked). The printed `tls="..."` string narrows it down.
- **Connect spins right after `Time: syncing via NTP`** — UDP/NTP is blocked on your network. Without a valid time the cert's `notBefore`/`notAfter` can't be checked and TLS will refuse. Allow outbound NTP, or set the clock another way.
- **`FAIL rc=5`** — TLS succeeded but the broker rejected your username/password. Check `MQTT_USER` / `MQTT_PASSWORD`.
- **Works on port 1883 but not 8883** — you're pointing at the broker's plaintext listener, or the broker has no TLS listener configured. 8883 must be a TLS listener.
- **`DHT read failed, skipping publish`** — pull-up resistor missing, wrong pin, or DHT22 wired backwards. DHT22 needs 1–2 s between reads; the 30 s interval is comfortable.
- **WiFi connect spins forever** — `WIFI_SSID` is wrong, or the network is 5 GHz only. ESP32 (non-S3) is 2.4 GHz only.

## Security note

This sketch exists to keep your broker traffic private and authenticated, so treat the secrets accordingly. Never commit `config.h` — the `.gitignore` here already excludes it; only `config.h.example` is tracked. Pin the narrowest CA you can (a specific root, not a bundle of every public CA), give the device its own least-privilege MQTT user, and rotate that credential if a board is lost. For mutual auth, extend this with a client certificate via `tlsClient.setCertificate()` / `setPrivateKey()`.

## License

MIT — see [LICENSE](LICENSE).

## Got stuck?

Drop by [fluidwire.com](https://fluidwire.com/) — we ship IoT building blocks and are happy to help.
