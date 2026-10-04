# Oscilloscope

Nucleo G474RE with the `adafruit_2_8_tft_touch_v2` display shield, using Zephyr 3.7 and LVGL 8.

The first `zephyr,user` ADC channel in `nucleo_g474re.overlay` supplies a scrolling green voltage trace. The display shows 501 points sampled at a nominal 500 samples/second: 1000 ms across the plot, or 100 ms per horizontal division. The vertical range is 0–3300 mV, with 1100 mV per division. The footer shows the latest voltage.

Sampling runs in a timer-paced thread with higher priority than the display thread. Samples pass through a queue to the main thread, which alone calls LVGL. Drawing runs approximately every 50 ms plus rendering time. Missed timer deadlines and ADC failures retain their time slots. The trace holds the last voltage until the next measurement arrives, then connects the two measured endpoints with a straight line across those slots. The readout remains the latest measured voltage. A full queue resets the history.

This is a scrolling view for slowly changing signals. Sampling uses software scheduling and has jitter; there is no trigger or hardware-timed DMA capture yet. Frequencies approaching or exceeding 250 Hz can alias at this sample rate.

## Build on this Mac

Activate the installed toolchain and the project's Zephyr environment before building:

```sh
export PATH=/opt/nordic/ncs/toolchains/185bb0e3b6/bin:$PATH
export ZEPHYR_TOOLCHAIN_VARIANT=zephyr
export ZEPHYR_SDK_INSTALL_DIR=/opt/nordic/ncs/toolchains/185bb0e3b6/opt/zephyr-sdk
export CCACHE_DIR=/private/tmp/oscilloscope-ccache
source ../zephyr_3.7/zephyr/zephyr-env.sh
west build -d build-local -b nucleo_g474re . -- \
  -DSHIELD=adafruit_2_8_tft_touch_v2 \
  -DUSER_CACHE_DIR=/private/tmp/oscilloscope-zephyr-cache
```

The resulting firmware is `build-local/zephyr/zephyr.hex` (also `.bin` and `.elf`). The existing `build` and `clion-build` directories use paths from the Docker environment, so use `build-local` for the local toolchain. With a connected board and a configured flash runner, run `west flash -d build-local` from the same activated environment.

## Adjusting the trace

`src/scope_config.h` defines `SAMPLE_PERIOD_MS`, `POINT_COUNT`, `DISPLAY_PERIOD_MS`, and `VOLTAGE_MAX_MV`. The displayed time span is `(POINT_COUNT - 1) * SAMPLE_PERIOD_MS`. The current ADC configuration assumes a 3300 mV reference and unity gain with no external voltage-divider compensation.

For hardware verification, ground the configured ADC input and check for a flat trace near zero. Then apply a known voltage within the configured 0–3.3 V input range and check the height and readout. A slow, offset waveform should scroll from right to left. Actual sampling timing, voltage accuracy, and display appearance require verification on the board.

## Source layout

- `src/main.c`: initializes the app and coordinates each display update.
- `src/scope_config.h`: sampling period, point count, display delay, voltage range, and sampler resource settings.
- `src/scope_sampler.c`: ADC setup, timer-paced sampling, queue, and overrun notifications. It does not depend on LVGL.
- `src/scope_trace.c`: chart series history and interpolation across missing sample slots.
- `src/scope_ui.c`: display initialization, chart appearance, labels, and rendering.
- `src/board_init.c`: the ILI9341 power-rail settling delay, registered with `SYS_INIT` to run before display-driver initialization.

The sampler runs in its own thread. UI and trace functions run only on the main thread. Missing samples use `SCOPE_SAMPLE_MISSING` at the module boundary; the trace module translates that into LVGL's display representation.
