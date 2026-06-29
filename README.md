# Wiegand Reader ESP32

A small PlatformIO project for reading Wiegand-format card data with an ESP32/ESP8266 and exposing a simple web dashboard for the latest badge read.

## Features

- Reads Wiegand D0/D1 input lines
- Tracks reader connection state and line levels
- Exposes a lightweight web UI over Wi-Fi access point mode
- Shows binary, hex, and decimal values for the latest read

## Hardware

- ESP32 or ESP8266 board
- Wiegand reader connected to D0/D1 pins

## Setup

1. Copy [include/wifi_secrets.example.h](include/wifi_secrets.example.h) to [include/wifi_secrets.h](include/wifi_secrets.h) and update the Wi-Fi credentials as needed.
2. Build and upload with PlatformIO.
3. Connect to the ESP access point named `Wiegand` and open the web UI at the device IP address.

## Notes

The project uses the Wiegand library and is intended for local prototyping and testing.
