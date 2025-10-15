#include "pico/stdlib.h"
#include "FreeRTOS.h"
#include "task.h"
#include "timers.h"

#include "pico/cyw43_arch.h"

#include "stdbool.h"
#include <math.h>
#include <power_status/power_status.h>
#include "hardware/adc.h"
#include "pico/float.h"

#include "hardware/i2c.h"
#include "oled/ssd1306.h"

#define OLED_SCL 15
#define OLED_SDA 14

TaskHandle_t powerHandle;

//Timer for triggering the callback function for checking power levels
TimerHandle_t xTimer;

bool old_battery_status = false;
bool battery_status = true; //1 means battery, 0 means powered
float old_voltage = -1;

const float min_battery_volts = 1.8f;
const float max_battery_volts = 5.0f;


ssd1306_t disp;

void oled_setup(void) {
    i2c_init(i2c1, 400000);
    gpio_set_function(OLED_SDA, GPIO_FUNC_I2C);
    gpio_set_function(OLED_SCL, GPIO_FUNC_I2C);
    gpio_pull_up(OLED_SDA);
    gpio_pull_up(OLED_SCL);

    disp.external_vcc=false;
    //The display is initialized to be 128 by 64 pixels large
    ssd1306_init(&disp, 128, 64, 0x3C, i2c1);
    ssd1306_clear(&disp);
}

void oled_print(char* word){
    ssd1306_clear(&disp);
    ssd1306_draw_string(&disp, 8, 24, 1, word);
    ssd1306_show(&disp);
}


void vBlinkTask() {
    for (;;) {
        cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, 1);
        sleep_ms(250);
        cyw43_arch_gpio_put(CYW43_WL_GPIO_LED_PIN, 0);
        sleep_ms(250);
    }
}

void initialPowerCheck(){
    //Get power source
    if (power_source(&battery_status) != PICO_OK) {
        return;
    }
    //If power source is battery
    if (battery_status){
        // Get voltage
        float voltage = 0;
        int voltage_return = power_voltage(&voltage);
        voltage = floorf(voltage * 100) / 100;

        //Calculate battery percentage
        char percent_buf[10] = {0};
        int percent_val;

        percent_val = (int) (((voltage - min_battery_volts) / (max_battery_volts - min_battery_volts)) * 100);
        snprintf(percent_buf, sizeof(percent_buf), " (%d%%)", percent_val);
        oled_print(percent_buf);
    } else {
        oled_print("Plugged in.");
    }
}

void vPowerTask(){
    powerHandle = xTaskGetCurrentTaskHandle();
    for (;;){
        xTaskNotifyWait(0, 0, NULL, portMAX_DELAY);
        if (power_source(&battery_status) != PICO_OK) {
            continue;
        }

        // Get voltage
        float voltage = 0;
        int voltage_return = power_voltage(&voltage);
        voltage = floorf(voltage * 100) / 100;

        char percent_buf[10] = {0};
        int percent_val;

        //Check if power source has changed
        if (old_battery_status != battery_status){
            if (!battery_status){
                oled_print("Plugged in.");
            } else {
                memset(percent_buf, 0, sizeof(percent_buf));
                percent_val = (int) (((voltage - min_battery_volts) / (max_battery_volts - min_battery_volts)) * 100);
                snprintf(percent_buf, sizeof(percent_buf), " (%d%%)", percent_val);
                oled_print(percent_buf);
            }
            old_battery_status = battery_status;
        } 

        //Check if voltage has changed significantly
        if (old_voltage != voltage) {
 
            if (battery_status && fabsf(old_voltage - voltage) > 0.1) {
                memset(percent_buf, 0, sizeof(percent_buf));
                percent_val = (int) (((voltage - min_battery_volts) / (max_battery_volts - min_battery_volts)) * 100);
                snprintf(percent_buf, sizeof(percent_buf), " (%d%%)", percent_val);
                oled_print(percent_buf);
            }

            old_voltage = voltage;
        }
    } 
}


void check_battery(){
    printf("Timer triggered!\n");
    //printf("TEST LED Pin: %d\n", cyw43_arch_gpio_get(CYW43_WL_GPIO_LED_PIN));
    xTaskNotifyFromISR(powerHandle, NULL, eNoAction, NULL);
}

void main() {
    stdio_init_all();

    if (cyw43_arch_init()) {
        return;
    }

    adc_init();

    oled_setup();
    oled_print("Testing...");

    initialPowerCheck();

    xTimer = xTimerCreate
     (  //Just a text name, not used by the RTOS kernel. 
        "Power Status Check Timer",
        //The timer period in ticks, must be greater than 0.
         200,
        // The timers will auto-reload themselves when they expire.
        pdTRUE,
        //The ID is used to store a count of the number of times the
        //timer has expired, which is initialised to 0.
        ( void * ) 0,
        //Each timer calls the same callback when it expires.
        check_battery
    );

    xTimerStart(xTimer, 0);

    printf("Starting task...\n");
    xTaskCreate(vBlinkTask, "Blink Task", 128, NULL, 1, NULL);
    xTaskCreate(vPowerTask, "Power Monitoring Task", 128, NULL, 1, NULL);
    vTaskStartScheduler();
}
