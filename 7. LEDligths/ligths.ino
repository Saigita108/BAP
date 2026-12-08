#include <Arduino.h>

// RGB LED strip pins
#define RED_PIN 39
#define GREEN_PIN 40
#define BLUE_PIN 41

void setColor(int red, int green, int blue); // defined at the bottom

void setup()
{
    Serial.begin(115200);

    // Configure pins
    pinMode(RED_PIN, OUTPUT);
    pinMode(GREEN_PIN, OUTPUT);
    pinMode(BLUE_PIN, OUTPUT);

    // Turn all lights off
    setColor(0, 0, 0);

    Serial.println("RGB LED strip ready");
}

void loop()
{
    // Red
    Serial.println("Red");
    setColor(255, 0, 0);
    delay(2000);

    // Green
    Serial.println("Green");
    setColor(0, 255, 0);
    delay(2000);

    // Blue
    Serial.println("Blue");
    setColor(0, 0, 255);
    delay(2000);

    // Yellow
    Serial.println("Yellow");
    setColor(255, 255, 0);
    delay(2000);

    // Purple
    Serial.println("Purple");
    setColor(150, 0, 255);
    delay(2000);

    // Pink
    Serial.println("Pink");
    setColor(255, 0, 100);
    delay(2000);

    // Cyan
    Serial.println("Cyan");
    setColor(0, 255, 255);
    delay(2000);

    // White
    Serial.println("White");
    setColor(255, 255, 255);
    delay(2000);

    // Turn off
    Serial.println("Lights off");
    setColor(0, 0, 0);
    delay(2000);
}

// Function to control RGB colours
void setColor(int red, int green, int blue)
{
    analogWrite(RED_PIN, red);
    analogWrite(GREEN_PIN, green);
    analogWrite(BLUE_PIN, blue);
}