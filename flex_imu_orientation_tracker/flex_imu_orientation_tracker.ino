/*
  Flex sensor + MPU6050 orientation tracker

  Reads a bend angle from a flex sensor and roll, pitch and yaw from an
  MPU6050, then prints them to the serial monitor at 115200 baud as:

    flex, (roll,pitch,yaw)      angles in degrees

  Keep the board still for the first two seconds while the gyro is calibrated.
*/

#include <Wire.h>
#include <math.h>

/* ================= SETTINGS ================= */

// Flex sensor: replace these two readings with your own calibration
const int   FLEX_PIN    = A0;
const float ADC_AT_0    = 621.51;   // reading when the sensor is straight
const float ADC_AT_90   = 388.05;   // reading when it is bent to 90 degrees
const int   FLEX_SAMPLES = 10;      // readings in the moving average

// MPU6050
const int   MPU_ADDR       = 0x68;
const float GYRO_SCALE     = 131.0;   // LSB per deg/s at the +/-250 deg/s range
const int   GYRO_CAL_SAMPLES = 300;

// Orientation filter
const float COMPLEMENTARY_ALPHA  = 0.98;    // share taken from the gyro
const float STILL_GYRO_THRESHOLD = 0.5;     // deg/s; below this the board counts as still
const float BIAS_LEARN_RATE      = 0.002;   // smaller = slower correction

// Timing
const unsigned long LOOP_PERIOD_US  = 10000;   // 100 updates per second
const unsigned long PRINT_PERIOD_MS = 50;      // 20 lines per second

/* ================= STATE ================= */

struct Vec3 { float x, y, z; };

Vec3 accel;                      // raw accelerometer reading
Vec3 gyroRaw;                    // raw gyro reading
Vec3 gyroBias = {0, 0, 0};       // gyro reading when still, in raw units
float roll = 0, pitch = 0, yaw = 0;

int  flexReadings[FLEX_SAMPLES];
long flexSum = 0;
int  flexIndex = 0;

unsigned long lastUpdateUs = 0;
unsigned long lastPrintMs = 0;

/* ================= FLEX SENSOR ================= */

void startFlex() {
  for (int i = 0; i < FLEX_SAMPLES; i++) {
    flexReadings[i] = analogRead(FLEX_PIN);
    flexSum += flexReadings[i];
  }
}

// One reading per loop. The moving average removes noise without blocking.
void updateFlex() {
  flexSum -= flexReadings[flexIndex];
  flexReadings[flexIndex] = analogRead(FLEX_PIN);
  flexSum += flexReadings[flexIndex];
  flexIndex = (flexIndex + 1) % FLEX_SAMPLES;
}

float flexAngle() {
  float adc = flexSum / (float)FLEX_SAMPLES;
  float angle = (adc - ADC_AT_0) * 90.0 / (ADC_AT_90 - ADC_AT_0);
  return -constrain(angle, 0.0, 90.0);   // negative on purpose: bending counts as minus
}

/* ================= MPU6050 ================= */

int16_t readInt16() {
  int high = Wire.read();   // two statements, so the byte order is certain
  int low  = Wire.read();
  return (int16_t)((high << 8) | low);
}

bool startMPU() {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(0x6B);   // power management register
  Wire.write(0);      // wake up
  return Wire.endTransmission(true) == 0;
}

// Returns false if the sensor does not answer
bool readMPU() {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(0x3B);   // first accelerometer register
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(MPU_ADDR, 14, 1) != 14) return false;

  accel.x = readInt16();
  accel.y = readInt16();
  accel.z = readInt16();
  readInt16();        // temperature, not used
  gyroRaw.x = readInt16();
  gyroRaw.y = readInt16();
  gyroRaw.z = readInt16();
  return true;
}

void calibrateGyro() {
  Vec3 sum = {0, 0, 0};
  int count = 0;
  for (int i = 0; i < GYRO_CAL_SAMPLES; i++) {
    if (readMPU()) {
      sum.x += gyroRaw.x;
      sum.y += gyroRaw.y;
      sum.z += gyroRaw.z;
      count++;
    }
    delay(5);
  }
  if (count > 0) {
    gyroBias.x = sum.x / count;
    gyroBias.y = sum.y / count;
    gyroBias.z = sum.z / count;
  }
}

/* ================= ORIENTATION ================= */

float accelRoll()  { return atan2(accel.y, accel.z) * 180.0 / PI; }
float accelPitch() { return atan2(-accel.x, sqrt(accel.y * accel.y + accel.z * accel.z)) * 180.0 / PI; }

// Keeps an angle between -180 and 180, so 179 and -179 count as 2 degrees apart
float wrap180(float angle) {
  while (angle > 180.0)  angle -= 360.0;
  while (angle < -180.0) angle += 360.0;
  return angle;
}

void updateOrientation(float dt) {
  Vec3 rate = {
    (gyroRaw.x - gyroBias.x) / GYRO_SCALE,
    (gyroRaw.y - gyroBias.y) / GYRO_SCALE,
    (gyroRaw.z - gyroBias.z) / GYRO_SCALE
  };

  // While the board is still, whatever the gyro reports is bias. Learn it from
  // the rate, never from the angle: a board resting at a tilt has no drift.
  bool still = fabs(rate.x) < STILL_GYRO_THRESHOLD &&
               fabs(rate.y) < STILL_GYRO_THRESHOLD &&
               fabs(rate.z) < STILL_GYRO_THRESHOLD;
  if (still) {
    gyroBias.x += BIAS_LEARN_RATE * (gyroRaw.x - gyroBias.x);
    gyroBias.y += BIAS_LEARN_RATE * (gyroRaw.y - gyroBias.y);
    gyroBias.z += BIAS_LEARN_RATE * (gyroRaw.z - gyroBias.z);
  }

  // The gyro is accurate over short times
  roll  = wrap180(roll + rate.x * dt);
  pitch = pitch + rate.y * dt;
  yaw   = wrap180(yaw + rate.z * dt);

  // The accelerometer knows which way is down, so it corrects roll and pitch.
  // It cannot see yaw, which therefore still drifts slowly.
  roll  = wrap180(roll + (1 - COMPLEMENTARY_ALPHA) * wrap180(accelRoll() - roll));
  pitch = pitch + (1 - COMPLEMENTARY_ALPHA) * (accelPitch() - pitch);
}

/* ================= MAIN ================= */

void setup() {
  Serial.begin(115200);
  Wire.begin();
  startFlex();

  while (!startMPU() || !readMPU()) {
    Serial.println("MPU6050 not found. Check the wiring.");
    delay(1000);
  }
  delay(100);
  calibrateGyro();

  // Start from the real tilt instead of zero
  if (readMPU()) {
    roll  = accelRoll();
    pitch = accelPitch();
  }
  lastUpdateUs = micros();
}

void loop() {
  unsigned long now = micros();
  if (now - lastUpdateUs < LOOP_PERIOD_US) return;
  float dt = (now - lastUpdateUs) / 1000000.0;
  lastUpdateUs = now;

  updateFlex();
  if (readMPU()) updateOrientation(dt);

  if (millis() - lastPrintMs >= PRINT_PERIOD_MS) {
    lastPrintMs = millis();
    Serial.print(flexAngle(), 2);
    Serial.print(", (");
    Serial.print(roll, 2);  Serial.print(",");
    Serial.print(pitch, 2); Serial.print(",");
    Serial.print(yaw, 2);
    Serial.println(")");
  }
}
