#include <Arduino.h>
#include <Wire.h>

#define MPU_ADDR 0x68

// MPU-6500 registers
#define WHO_AM_I     0x75
#define PWR_MGMT_1   0x6B
#define ACCEL_XOUT_H 0x3B
#define GYRO_XOUT_H  0x43

// DRV8833 Pin configuration
#define MOTOR_A_IN1 3
#define MOTOR_A_IN2 4
#define MOTOR_B_IN1 5
#define MOTOR_B_IN2 6

// PWM Configurations for ESP32-C3
#define PWM_FREQ      5000
#define PWM_RES       8      // 8-bit resolution (0-255)
#define CH_A1         0
#define CH_A2         1
#define CH_B1         2
#define CH_B2         3

/* =========================================================================
 * PID TUNING & MOTOR CONFIGURATION GUIDE
 * =========================================================================
 * 1. MOTOR_B_DIRECTION: If the motors spin in opposite directions (spinning 
 * in circles), flip this between 1 and -1.
 * 2. MOTOR_GLOBAL_DIR: If BOTH motors move the wrong way (e.g., robot falls 
 * forward, but motors run backward), flip this between 1 and -1.
 * 3. MOTOR_MIN_SPEED: Increase this until your robot's wheels *just* start to 
 * twitch when a tiny tilt occurs. This overcomes gearbox friction.
 * 4. Kp (Proportional): High enough to make the robot aggressively try to 
 * stay upright, even if it violently shakes back and forth.
 * 5. Kd (Derivative): Increase this after Kp is set to dampen and smo[[[[[[;;.......;/oth 
 * out that violent shaking.
 * 6. Ki (Integral): Use a tiny value last to stop any slow, drifting leans.
 * ========================================================================= */
float Kp = 45.0;              // Proportional gain
float Ki = 0.0;               // Integral gain
float Kd = 4.0;               // Derivative gain

int MOTOR_MIN_SPEED = 100;     // Minimum PWM to overcome physical motor friction
int MOTOR_GLOBAL_DIR = -1;     // Global direction modifier (1 or -1)a
int MOTOR_B_DIRECTION = -1;   // Inverts Motor B relative to Motor A (1 or -1)

// Target angle (Adjust this until your robot stands perfectly vertical)
float targetAngle = 0.0;     // Center of gravity is rarely exactly 0.0 degrees

// Filter and PID Variables 
float robotAngle = 0.0;
float integral = 0.0;
float lastError = 0.0;
unsigned long lastTime = 0;

// Functions for MPU communication
void writeRegister(uint8_t reg, uint8_t value) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(reg);
  Wire.write(value);
  Wire.endTransmission();
}

uint8_t readRegister(uint8_t reg) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(reg);
  Wire.endTransmission(false);
  Wire.requestFrom(MPU_ADDR, 0x01);
  return Wire.read();
}

int16_t read16(uint8_t reg) {
  Wire.beginTransmission(MPU_ADDR);
  Wire.write(reg);
  Wire.endTransmission(false);
  Wire.requestFrom(MPU_ADDR, 0x02);
  return (Wire.read() << 8) | Wire.read();
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  // Initialize I2C (Pins 8 and 9)
  Wire.begin(8, 9);        
  Wire.setClock(400000);     // 400kHz Fast Mode

  // Wake up MPU-6500
  writeRegister(PWR_MGMT_1, 0x00);
  delay(100);

  uint8_t whoami = readRegister(WHO_AM_I);
  if (whoami != 0x70) {
    Serial.println("MPU-6500 not detected.");
    while (1);
  }
  Serial.println("MPU-6500 OK");

  // Configure ESP32 PWM Channels using LEDC API
  ledcSetup(CH_A1, PWM_FREQ, PWM_RES);
  ledcSetup(CH_A2, PWM_FREQ, PWM_RES);
  ledcSetup(CH_B1, PWM_FREQ, PWM_RES);
  ledcSetup(CH_B2, PWM_FREQ, PWM_RES);

  // Attach pins to channels
  ledcAttachPin(MOTOR_A_IN1, CH_A1);
  ledcAttachPin(MOTOR_A_IN2, CH_A2);
  ledcAttachPin(MOTOR_B_IN1, CH_B1);
  ledcAttachPin(MOTOR_B_IN2, CH_B2);

  lastTime = micros();
}

void loop() {
  // --- 1. Timing Calculation ---
  unsigned long currentTime = micros();
  float dt = (currentTime - lastTime) / 1000000.0; 
  lastTime = currentTime;

  // --- 2. Read Sensors ---
  int16_t ax = read16(ACCEL_XOUT_H);
  int16_t ay = read16(ACCEL_XOUT_H + 2);
  int16_t az = read16(ACCEL_XOUT_H + 4);
  int16_t gy = read16(GYRO_XOUT_H + 2); 

  // --- 3. Calculate Pitch Angle ---
  float accAngle = atan2((float)ay, (float)az) * 180.0 / M_PI;
  float gyroRate = (float)gy / 131.0;

  // Complementary Filter
  robotAngle = 0.98 * (robotAngle + gyroRate * dt) + 0.02 * accAngle;

  // Safety cutoff: If the robot falls over completely (> 45 degrees), shut off motors
  if (abs(robotAngle) > 45.0) {
    ledcWrite(CH_A1, 0); ledcWrite(CH_A2, 0);
    ledcWrite(CH_B1, 0); ledcWrite(CH_B2, 0);
    integral = 0; // Reset integral to prevent windup while flat
    Serial.println("Crashed - Motors Disabled");
    delay(100);
    return;
  }

  // --- 4. PID Controller ---
  float error = targetAngle - robotAngle;
  integral += error * dt;
  integral = constrain(integral, -150, 150); // Windup protection
  float derivative = (error - lastError) / dt;
  lastError = error;

  float pidOutput = (Kp * error) + (Ki * integral) + (Kd * derivative);
  
  // Apply global direction modifier
  pidOutput *= MOTOR_GLOBAL_DIR;

  // --- 5. Drive Motors with Friction & Direction Compensation ---
  int motorSpeed = 0;

  if (pidOutput > 0) {
    // Map and scale the PID output to kick past motor stiction deadband
    motorSpeed = map((int)pidOutput, 0, 255, MOTOR_MIN_SPEED, 255);
    motorSpeed = constrain(motorSpeed, MOTOR_MIN_SPEED, 255);

    // Motor A drives Forward
    ledcWrite(CH_A1, motorSpeed);
    ledcWrite(CH_A2, 0);
    
    // Motor B drives Forward (accounting for inverted configuration)
    if (MOTOR_B_DIRECTION == 1) {
      ledcWrite(CH_B1, motorSpeed);
      ledcWrite(CH_B2, 0);
    } else {
      ledcWrite(CH_B1, 0);
      ledcWrite(CH_B2, motorSpeed);
    }
  } 
  else if (pidOutput < 0) {
    motorSpeed = map(abs((int)pidOutput), 0, 255, MOTOR_MIN_SPEED, 255);
    motorSpeed = constrain(motorSpeed, MOTOR_MIN_SPEED, 255);

    // Motor A drives Backward
    ledcWrite(CH_A1, 0);
    ledcWrite(CH_A2, motorSpeed);
    
    // Motor B drives Backward (accounting for inverted configuration)
    if (MOTOR_B_DIRECTION == 1) {
      ledcWrite(CH_B1, 0);
      ledcWrite(CH_B2, motorSpeed);
    } else {
      ledcWrite(CH_B1, motorSpeed);
      ledcWrite(CH_B2, 0);
    }
  } 
  else {
    // Stop completely
    ledcWrite(CH_A1, 0);   ledcWrite(CH_A2, 0);
    ledcWrite(CH_B1, 0);   ledcWrite(CH_B2, 0);
  }

  // Debugging output
  Serial.print("Angle: "); Serial.print(robotAngle);
  Serial.print(" | Target: "); Serial.print(targetAngle);
  Serial.print(" | Motor Speed: "); Serial.println(motorSpeed);

  delay(5); // Keep loop running fast (~200Hz)
}