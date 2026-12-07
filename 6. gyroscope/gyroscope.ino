#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#define SDA_PIN 8
#define SCL_PIN 9
Adafruit_MPU6050 mpu;
void setup()
{
    Serial.begin(115200);
    Wire.begin(SDA_PIN, SCL_PIN);
    Serial.println("Starting MPU6050...");
    if (!mpu.begin())
    {
        Serial.println("MPU6050 not found!");
        while (true)
        {
            delay(100);
        }
    }
    Serial.println("MPU6050 connected!");
    Serial.println("Move the sensor to test it.");
    mpu.setAccelerometerRange(MPU6050_RANGE_4_G);
    mpu.setGyroRange(MPU6050_RANGE_500_DEG);
    mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);
}
void loop()
{
    sensors_event_t a, g, temp;
    mpu.getEvent(&a, &g, &temp);
    float acceleration = sqrt(a.acceleration.x * a.acceleration.x + a.acceleration.y * a.acceleration.y + a.acceleration.z * a.acceleration.z);
    float rotation = sqrt(g.gyro.x * g.gyro.x + g.gyro.y * g.gyro.y + g.gyro.z * g.gyro.z);
    if (abs(acceleration - 9.81) > 1.5 || rotation > 0.3)
    {
        Serial.println("Movement detected!");

        Serial.print("Acceleration: ");
        Serial.print(acceleration);
        Serial.println(" m/s²");

        Serial.print("Rotation: ");
        Serial.print(rotation * 180.0 / PI);
        Serial.println(" degrees/s");

        Serial.println("-------------------");
    }
    delay(50);
}