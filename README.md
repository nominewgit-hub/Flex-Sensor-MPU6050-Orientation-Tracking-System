# Flex and IMU orientation tracker

An Arduino sketch that measures how far something bends and which way it is tilted. It combines a flex sensor with an MPU6050 motion sensor.

**Status:** the drift correction and timing were rewritten in December 2026 and tested in a simulated board. The test on real hardware is still to come. The earlier sketch is in the commit history.

## What it does

- Measures bend from 0 to 90 degrees with a flex sensor
- Estimates roll, pitch and yaw 100 times per second
- Corrects slow gyro drift while the board is still
- Reports a wiring problem instead of printing wrong numbers

## Wiring

| Part | Arduino Uno or Nano |
| --- | --- |
| MPU6050 SDA | A4 |
| MPU6050 SCL | A5 |
| MPU6050 VCC, GND | Supply voltage for your module, GND |
| Flex sensor, in a voltage divider with a fixed resistor | A0 |

On an Arduino Mega, use pin 20 for SDA and pin 21 for SCL.

## Run it

1. Open `flex_imu_orientation_tracker/flex_imu_orientation_tracker.ino` in the Arduino IDE.
2. Set `ADC_AT_0` and `ADC_AT_90` to your sensor's readings when straight and when bent to 90 degrees.
3. Upload, and keep the board still for the first two seconds.
4. Open the serial monitor at 115200 baud.

Each line holds the bend, then roll, pitch and yaw, in degrees:

```text
-44.76, (12.31,-3.02,0.95)
```

The bend angle is negative on purpose.

## How it works

The gyro follows fast movement well but drifts. The accelerometer knows which way is down but is noisy. A complementary filter takes 98% from the gyro and 2% from the accelerometer on every update, which keeps the strengths of both.

When the gyro reads less than 0.5 degrees per second on every axis, the board counts as still. Whatever the gyro reports then is treated as error and slowly removed.

## Limits

- Yaw drifts over time, because the accelerometer cannot see rotation around the vertical axis. A magnetometer would fix this.
- Rotation slower than 0.5 degrees per second is partly mistaken for drift.
- The bend calibration belongs to one sensor and one resistor. Measure your own.
