/***************************************************************************//**
 * @file
 * @brief Top level application functions
 *******************************************************************************
 * # License
 * <b>Copyright 2020 Silicon Laboratories Inc. www.silabs.com</b>
 *******************************************************************************
 *
 * The licensor of this software is Silicon Laboratories Inc. Your use of this
 * software is governed by the terms of Silicon Labs Master Software License
 * Agreement (MSLA) available at
 * www.silabs.com/about-us/legal/master-software-license-agreement. This
 * software is distributed to you in Source Code format and is governed by the
 * sections of the MSLA applicable to Source Code.
 *
 ******************************************************************************/

/***************************************************************************//**
 * Includes
 ******************************************************************************/

#include "sl_simple_led.h"
#include "sl_simple_led_instances.h"
#include "sl_simple_button.h"
#include "sl_simple_button_instances.h"
#include "sl_sleeptimer.h"
#include "em_cmu.h"
#include "em_device.h"
#include "em_chip.h"
#include "em_gpio.h"
#include "em_timer.h"
#include "app_log.h"
#include "stdio.h"
#include "ustimer.h"
#include "sl_iostream.h"
#include "sl_iostream_init_instances.h"
#include "sl_iostream_handles.h"
#include "string.h"
#include "stdint.h"
#include "app.h"
#include "em_common.h"
#include "math.h"
#include "sl_udelay.h"
#include "app_assert.h"
#include "sl_sleeptimer.h"
#include "mikroe_mq7.h"

/***************************************************************************//**
 * Defines and Variables
 ******************************************************************************/

#ifndef TOOGLE_sl_sleeptimer_delay_millisecond
#define TOOGLE_sl_sleeptimer_delay_millisecond         500
#endif

#define READING_INTERVAL_MSEC 2000
#define LED_GREEN_PIN 3
#define LED_YELLOW_PIN 2
#define LED_RED_PIN 1
#define LED_PORT gpioPortB

#define RO 0.40816
#define b 1.41714860949
#define m -0.30776

static volatile bool timer_is_expire = false;
static sl_sleeptimer_timer_handle_t app_timer_handle;

int button_state = 0;
/***************************************************************************//**
 * Functions
 ******************************************************************************/

static void app_timer_cb(sl_sleeptimer_timer_handle_t *handle, void *data)
{
  (void) handle;
  (void) data;

  timer_is_expire = true;
}

void timerInit() {
  CMU_ClockEnable(cmuClock_TIMER0, true);
  USTIMER_Init();
  sl_sleeptimer_init();
}

void MQ2_Init() {
  if (mikroe_mq7_init(IADC0) == SL_STATUS_OK) {
      app_log("Initialize CO sensor successfully\n");

      sl_sleeptimer_start_periodic_timer(&app_timer_handle,
                                         READING_INTERVAL_MSEC,
                                         app_timer_cb,
                                         (void *) NULL,
                                         0,
                                         0);
    }
}

bool MQ2_Read(float *ppm, float *voltage) {
  float output, RS, RSRORatio, ppmInLog;
  if (timer_is_expire == true) {
    timer_is_expire = false;
    if (mikroe_mq7_read_an_pin_voltage(&output) == SL_STATUS_OK) {
      *voltage = output;
      RS = (5 - output) / output;
      RSRORatio = RS / RO;
      ppmInLog = (log10(RSRORatio) - b) / m;
      *ppm = pow(10, ppmInLog);
      return true;
    } else {
      return false;
    }
  }

}

bool DHT11_Read(uint8_t *temperature, uint8_t *humidity) {
    uint8_t bits[5] = {0};
    uint8_t cnt = 7;
    uint8_t idx = 0;

    // Send start signal
    GPIO_PinModeSet(gpioPortB, 4, gpioModePushPull, 0);
    sl_sleeptimer_delay_millisecond(18);
    GPIO_PinModeSet(gpioPortB, 4, gpioModeInput, 1);
    USTIMER_Delay(40);

    // Check DHT11 response
    if (GPIO_PinInGet(gpioPortB, 4) == 1) return false;
    USTIMER_Delay(80);
    if (GPIO_PinInGet(gpioPortB, 4) == 0) return false;
    USTIMER_Delay(80);

    // Read data
    for (int i = 0; i < 40; i++) {
        while (GPIO_PinInGet(gpioPortB, 4) == 0);
        USTIMER_Delay(30);
        if (GPIO_PinInGet(gpioPortB, 4) == 1) bits[idx] |= (1 << cnt);
        while (GPIO_PinInGet(gpioPortB, 4) == 1);
        if (cnt == 0) {
            cnt = 7;
            idx++;
        } else {
            cnt--;
        }
    }

    // Convert and verify checksum
    uint8_t checksum = bits[0] + bits[1] + bits[2] + bits[3];
    if (bits[4] != checksum) return false;
    *humidity = bits[0];
    *temperature = bits[2];
    return true;
}

/***************************************************************************//**
 * Initialize application.
 ******************************************************************************/
void app_init(void) {
  timerInit();
  MQ2_Init();
  GPIO_PinModeSet(LED_PORT, LED_GREEN_PIN, gpioModePushPull, 0);
  GPIO_PinModeSet(LED_PORT, LED_RED_PIN, gpioModePushPull, 0);
  GPIO_PinModeSet(LED_PORT, LED_YELLOW_PIN, gpioModePushPull, 0);
  GPIO_PinModeSet(gpioPortD, 2, gpioModePushPull, 0);
}

/***************************************************************************//**
 * App ticking function.
 ******************************************************************************/
void app_process_action(void) {
  uint8_t temperature, humidity;
  float ppm;
  float voltage;

  if (DHT11_Read(&temperature, &humidity) == true) {
    printf("Temperature: %d*C\n", temperature);
    printf("Humidity: %d%%\n", humidity);
  }

  if (MQ2_Read(&ppm, &voltage) == true) {
      printf("PPM: %f\n", ppm);
      printf("Voltage: %f\n", voltage);
  }

  if (temperature >= 50) {
    printf("Temp >= 50\n");
    GPIO_PinOutClear(gpioPortB, 1);
    GPIO_PinOutSet(gpioPortB, 3);
    GPIO_PinOutClear(gpioPortD, 2);
    sl_sleeptimer_delay_millisecond(1000);
    GPIO_PinOutSet(gpioPortD, 2);
  } if (ppm >= 200) {
    printf("PPM >= 200\n");
    GPIO_PinOutClear(gpioPortB, 2);
    GPIO_PinOutSet(gpioPortB, 3);
    GPIO_PinOutClear(gpioPortD, 2);
    sl_sleeptimer_delay_millisecond(5000);
    GPIO_PinOutSet(gpioPortD, 2);
    sl_sleeptimer_delay_millisecond(4000);
  } if (temperature < 50 && ppm < 200){
    printf("All Normal\n");
    GPIO_PinOutClear(gpioPortB, 3);
    GPIO_PinOutSet(gpioPortD, 2);
    GPIO_PinOutSet(gpioPortB, 2);
    GPIO_PinOutSet(gpioPortB, 1);
  }

  printf("\n");
  sl_sleeptimer_delay_millisecond(1000);

}

