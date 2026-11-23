# Truck firmware (v0)

ESP32-S3 (v0 board: ESP32-S3-DevKitC-1 N8, 8 MB flash) firmware for the toy-truck
beacon light and sound retrofit. C++17 on ESP-IDF v5.5.

Layout:

- `main/` - device entry point (`app_main`).
- `components/logic/` - pure logic, no ESP-IDF or FreeRTOS includes; builds on the host and on the device.
- `host_tests/` - GoogleTest suite for `components/logic` (all `test_*.cpp` files are picked up automatically).

## Install ESP-IDF v5.5

```sh
mkdir -p ~/esp && cd ~/esp
git clone -b v5.5 --recursive https://github.com/espressif/esp-idf.git
cd esp-idf && ./install.sh esp32s3
```

Activate it in every shell that runs `idf.py`:

```sh
. ~/esp/esp-idf/export.sh
```

## Build and flash

```sh
cd firmware
idf.py set-target esp32s3     # first time only
idf.py build
idf.py -p /dev/cu.usbmodemXXXX flash monitor
```

## Host tests

Needs only cmake and a C++17 compiler (GoogleTest v1.15.2 is fetched on first configure):

```sh
cmake -S firmware/host_tests -B firmware/host_tests/build
cmake --build firmware/host_tests/build
ctest --test-dir firmware/host_tests/build --output-on-failure
```
