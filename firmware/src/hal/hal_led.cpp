/* hal_led.cpp - Alarm LED'i (GPIO). */
#include "hal_led.h"

#include <Arduino.h>

#ifndef VAD_LED_PIN
#define VAD_LED_PIN 2
#endif

void hal_led_init(void)
{
    pinMode(VAD_LED_PIN, OUTPUT);
    digitalWrite(VAD_LED_PIN, LOW);
}

void hal_led_set(bool on)
{
    digitalWrite(VAD_LED_PIN, on ? HIGH : LOW);
}
