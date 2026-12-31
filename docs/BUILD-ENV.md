# Zephyr build environment

The firmware targets **Zephyr 4.2.0**, **Zephyr SDK 0.17.2** and the **Seeed Studio XIAO nRF52840 Sense** board identifier `xiao_ble/nrf52840/sense`.

1. Install the host tools and create a Python virtual environment using the Zephyr Getting Started guide. [Zephyr 4.2.0 documentation](https://docs.zephyrproject.org/4.2.0/zephyr.pdf)
2. With the virtual environment active, initialize a separate west workspace and fetch the matching modules.

   ```sh
   python -m pip install west
   west init -m https://github.com/zephyrproject-rtos/zephyr --mr v4.2.0 zephyrproject
   cd zephyrproject
   west update
   west zephyr-export
   west packages pip --install
   ```

3. Install Zephyr SDK 0.17.2 with the ARM toolchain following the SDK's instructions. [Zephyr SDK 0.17.2](https://github.com/zephyrproject-rtos/sdk-ng/releases/tag/v0.17.2)
4. From the west workspace, build the firmware using the path to your copy of this repository.

   ```sh
   west build -b xiao_ble/nrf52840/sense -d build/s3xy /path/to/s3xy-button/firmware
   ```

The UF2 is written to `build/s3xy/zephyr/zephyr.uf2`. Follow the [firmware flash and USB test instructions](../firmware/README.md#build-and-flash).
