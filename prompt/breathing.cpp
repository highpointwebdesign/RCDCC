#include <Arduino.h>
#include <math.h>

// LED Configuration
const int ledPin = 2;

// Breathing Configuration
const float breathingPeriod = 4000.0; // Full cycle in milliseconds
const int minBrightness = 0;
const int maxBrightness = 255;

void setup() {
    pinMode(ledPin, OUTPUT);
}

void loop() {

    // Calculate position within breathing cycle
    float phase = (millis() % (unsigned long)breathingPeriod)
                  / breathingPeriod;

    // Generate sine wave (-1 to +1)
    float sineValue = sin(2.0 * PI * phase - PI / 2.0);

    // Normalize sine wave to 0.0 - 1.0
    float normalized = (sineValue + 1.0) / 2.0;

    // Calculate LED brightness
    int brightness = minBrightness +
        (int)(normalized * (maxBrightness - minBrightness));

    // Apply brightness
    analogWrite(ledPin, brightness);

    delay(10);
}