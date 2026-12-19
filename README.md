# rp2_runtime_library
This repo contains source files for different sensor / devices which can be used in Pico/RP2xxx projects.
For example you can use the corresponding project template using the [Link](https://github.com/AErbsloeh/pico_runtime_example).

Enjoy. If you have questions and suggestions, please create an issue or contact the authors. Further examples can be found in this [repo](https://github.com/analogdevicesinc/no-OS/tree/main).


## Hardware Abstraction Layer (hal)
- [x] FIFO buffer (`hal/fifo`, queue)
- [x] FIFO sampling buffer (with DMA, `use_dma` in `fifo_t`)
- [x] DAQ interface with example (data type per stream, thread-safe for core 1)
- [x] Processing of DAQ data on core 1
- [x] RP2-ADC interface
- [x] SPI interface
- [x] Quad-SPI master with PIO (`hal/qspi`, single and quad lanes, flash commands like 0x6B / 0xEB / 0x32, data pins in a window of up to 8 GPIOs)
- [x] I2C interface
- [x] UART interface
- [x] USB interface
- [x] Clock generating with PIO module
- [x] Power handling for external devices (with/without feedback)
- [x] Timer interrupt
- [x] Setting of the system clock
- [x] CRC helper functions
- [x] Transport layer for USB, WiFi (TCP), Bluetooth Classic SPP and Ethernet with the W5500 (TCP or UDP) (`hal_transport_usb`, `hal_transport_wifi`, `hal_transport_bt`, `hal_transport_eth_tcp`, `hal_transport_eth_udp`, configuration in `transport_wifi_config.h`, `transport_bt_config.h` or `transport_eth_config.h` of the application: if the program links the transport and its folder has no such file, CMake copies the template of `hal/transport/config` there, an existing file is never overwritten) Ethernet and WiFi answer the discovery of the host (UDP broadcast, `hal/transport/transport_discovery.h`)
- [x] LED control
- [x] Pulse Width Modulation
- [x] Timer
- [x] Bluetooth Classic SPP for Pico (2) W and Raspberry Pi Radio Module 2
- [x] Pins and PIO clock of the radio chip CYW43439 (WiFi and Bluetooth) at runtime from the config header of the application (`TRANSPORT_WIFI_GPIO_*` in `transport_wifi_config.h`, `TRANSPORT_BT_GPIO_*` in `transport_bt_config.h`, `hal/transport/transport_cyw43.h`, pico SDK 2.1 or newer). Default: Pico W, Pico 2 W and Radio Module 2 (REG_ON 23, DATA 24, CLOCK 29, CS 25). A board without own CYW43 (e.g. `pico`, `pico2` with the Radio Module 2) sets `PICO_CYW43_SUPPORTED` to 1 before `pico_sdk_init()`
- [x] Wifi with different data packets like UDP
- [x] LED control of WS2812b (using PIO)
- [x] Clock Generator with GPIO output (using PIO)
- [x] JTAG master with GPIO bit-banging (`hal/jtag`, TAP control, IR/DR shift, IDCODE scan)


## Device Libraries
- [x] ADC ADS8881
- [x] ADC AD7779
- [x] ADC AD4858 (basic and CMOS interface)
- [x] DAC AD57x4
- [x] DAC AD5765
- [x] DAC LTC2668
- [x] Multiplexer: ADG1408
- [x] Multiplexer: ADGS1208
- [x] Digital Potentiometer: AD528x
- [x] Digital Potentiometer: AD526x
- [x] Digital Potentiometer: AD5141 (I2C, SPI)
- [x] Digital Potentiometer: AD5142A


## Peripheral Devices
- [x] SD card support
- [x] Ethernet module W5500 (TCP with `peri_w5500_tcp` or UDP with `peri_w5500_udp`, only server mode, Python examples available)
- [x] FPGA Handler + Flashing (SPI 1x, no bus alignment) for AMD, Lattice and CologneChip FPGAs
- [x] Adafruit OLED Display 4440 (SSD1306, 128x32 on I2C)
- [x] Programmable power supply LP873300 (LP8733xx, 2x Buck, 2x LDO)
- [x] Battery charger BQ25188
- [x] Clock generator Si5351A


## Sensor Libraries
- [x] Environment Sensor: SHT21
- [x] Environment Sensor with gas sensor: BME680 (I2C, raw values and compensation as integer, `sens_bme680_i2c`)
- [x] Accelerator: ADXL345
- [x] Accelerator and Gyroscope: BMI270
- [x] Light: VEML7700
- [x] Distance Estimation: VL6180x
- [x] Current Measuring Unit: PAC193X
- [x] Current Measuring Unit: PAC195X
- [x] Microphone Amplifier: MAX9814
