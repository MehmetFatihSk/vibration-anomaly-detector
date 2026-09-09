/* hal_led.h - Alarm LED'i. */
#ifndef HAL_LED_H
#define HAL_LED_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void hal_led_init(void);
void hal_led_set(bool on);

#ifdef __cplusplus
}
#endif
#endif /* HAL_LED_H */
