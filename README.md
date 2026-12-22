# Tiny Digital Sample Oscilloscope

<img src = "doc/PXL_20230504_105309379.jpg" title="Tiny Digital Sample Oscilloscope" width="320" height="240">

A small single-channel digital oscilloscope built around an STM32F103C8T6
(Cortex-M3, 72 MHz, 64 KB Flash, 20 KB RAM), a 2.2" 320x240 ILI9341 TFT and
an analog front end controlled by PWM.

## Specs

- Maximum sample rate: 1 Msps (1 us/sample, 25 us/div minimum timebase)
- Analog bandwidth: ~400 kHz
- Max input: 15 V
- Channels: 1
- External trigger input, selectable rising/falling edge
- Trigger modes: Auto, Normal, Single
- 2.2" 320x240 TFT screen (SPI, DMA accelerated)
- Rechargeable Li-ion battery with soft power button
- Built-in 1 kHz test signal for probe compensation / self-test

Note: the original README mentioned "barely 2 Msps". That was from an earlier
interleaved dual-ADC experiment; the current independent-ADC engine runs at
up to 1 Msps.

## Hardware

- MCU: STM32F103C8T6
- Display: ILI9341 (SPI1, 9 MHz, DMA on DMA1 Channel 3)
- Front end: LM321 op-amp, TS3A5017 analog switch (4 gain stages),
  LM2660 charge pump for the negative rail
- Power: MCP73811 Li-ion charger, RT9193-33 LDO, soft-power latch
- Controls: 5-way multi-switch (left/right/center + fast-repeat contacts)
- See `doc/` for schematic, PCB prints, assembly drawings and block diagrams

Pin summary (from `target/tdso/board.h`):

| Function | Pin |
|---|---|
| Analog input (ADC1 CH0) | PA0 |
| Battery sense (ADC2 CH1) | PA1 |
| Power button (ADC2 CH2 / soft-power drive) | PA2 |
| Vertical position PWM (TIM2 CH4) | PA3 |
| Test signal output (TIM3 CH3) | PB0 |
| Gain select | PB4, PB5 |
| Trigger comparator input (TIM1 CH1) | PA8 |
| Trigger level PWM (TIM2 CH1, partial remap 1) | PA15 |
| LCD | PA4-PA7, PB1, PB10, PB11 |
| Buttons | PB9, PB12-PB15 |

## Build

Requirements:

- `arm-none-eabi-gcc` toolchain (`make` uses `arm-none-eabi-gcc/g++/objcopy/size`)
- `make`

```sh
make            # build build/tdso/tdso.elf (+ size report)
make clean      # remove build/ (works even if the directory does not exist)
```

Output binaries are placed in `build/tdso/`.

## Flashing

- J-Link: `make program` (root makefile -> `flash` target, uses `JLink`)
- OpenOCD: `make -C target/tdso BUILD_DIR=$(pwd)/build/tdso ROOT_PATH=$(pwd) program`
  (or invoke `program` from `target/tdso` with `ROOT_PATH` set)

## Usage

- Power on: press the power button. Hold it for ~3 s to power off.
- Normal mode: hold CENTER at boot is **not** pressed -> oscilloscope UI.
- Test mode: hold CENTER while powering on, release after the LED blinks.
  Shows front-end/button/battery tests and a multi-switch slider test.
- Scope controls:
  - `LEFT` / `RIGHT`: decrease/increase the active control
  - `LEFT|LEFT2` / `RIGHT|RIGHT2`: fast step (4x)
  - `CENTER` (BUTTON_A): open the menu, select the highlighted item, or return
  - Main menu: Timebase (`T/Div`), Horizontal position (`H Pos`),
    `Trigger` submenu (Trigger level, Auto/Normal/Single, Rising/Falling),
    Vertical scale (`V/Div`), Vertical position (`V Pos`)

## Software architecture

```
+------------------------------------------+
|                   DSO                    |  app/dso.c
+------------------------------------------+
        |                        |
+----------------+     +-------------------+
|     Lib2d      |     |   Sample engine   |  lib/src/lib2d.c
+----------------+     +-------------------+
    |                       |         |
+--------+-------+     +---------+---------+
|  SPI   |  DMA  |     |  ADC    |   TIM   |
+--------+-------+     +---------+---------+
    |                       |         |
+----------------+     +-------------------+
|  TFT Display   |     |        AFE        |
+----------------+     +-------------------+
```

### Directory layout

| Path | Description |
|---|---|
| `app/` | Scope logic, UI/menus, front-end control, power, self-test |
| `lib/` | Portable LCD, 2D graphics/font, button libraries |
| `target/tdso/` | Board init, startup code, linker script, sample engine |
| `target/Drivers/` | CMSIS, STM32F1 HAL subset, SPI/DMA drivers, ILI9341 |
| `doc/` | Schematics, PCB, photos, sample-engine/clock diagrams |

### Sample engine

- **TIM4** generates the sample clock (18 MHz timer, `ARR = t_sample_us * 18`)
  and outputs `TRGO = OC4REF`.
- **ADC1 CH0 (PA0)** is triggered by TIM4; conversion results are moved to
  RAM by **DMA1 Channel 1** (2048 samples, 16-bit).
- **TIM1** is clocked in slave external-clock mode from TIM4's trigger
  output, counting samples. At half-buffer (sample 1024) it enables input
  capture on **TI1/PA8**. The selected trigger edge latches the current
  sample index into `CCR1`, which gives the trigger position in the buffer.
- DMA transfer-complete stops the timers and marks the capture as done.
- The display draws 301 columns (12 horizontal divisions, ~25 samples/div)
  centered on the trigger sample when a trigger occurred, or on the middle
  of the buffer otherwise.

ADC clock note: `CAP_Init()` currently sets ADC clock to PCLK2/4 = 18 MHz,
which is above the STM32F103 14 MHz datasheet limit. This is what makes the
1 us (1 Msps) sample period possible with a 14-cycle conversion. For strict
spec compliance use `/6` (12 MHz) and limit the shortest sample interval to
about 1.2 us (~850 ksps); see comments in `target/tdso/sample_engine.c`.

## Known limitations / possible next steps

- No settings persistence (flash EEPROM emulation) or calibration storage
- No USB / serial data export or PC connectivity
- Single-shot mode is minimal (needs explicit re-arm after stop)
- Trigger alignment and trigger capture mapping should be verified on real
  hardware for both edges and all timebases
- No automated tests / CI (could add host-side unit tests for pure helpers)
- Dead multi-channel and removed-target (`__BLUEBOARD__`, `__EMU__`) branches
  remain in places and can be cleaned up
