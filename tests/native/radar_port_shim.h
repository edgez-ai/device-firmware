#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "hardware_config.h"
struct device {int id;};extern struct device gpio0,gpio1,gpio2;
struct gpio_dt_spec {const struct device *port;unsigned pin,dt_flags;};
#define GPIO_ACTIVE_LOW 1
#define GPIO_OUTPUT_INACTIVE 0
#define GPIO_OUTPUT_ACTIVE 1
#define DT_PATH(x) 0
#define DT_NODELABEL(x) x
#define DEVICE_DT_GET(x) (&x)
#define IS_ENABLED(x) (x)
#define CONFIG_EZ_RADAR_OTA_SOP1_FIXED_LOW 0
#define CONFIG_EZ_RADAR_OTA_VERSION_COMMAND "version"
#ifdef NO_PREFIX
#define CONFIG_EZ_RADAR_OTA_VERSION_PREFIX ""
#else
#define CONFIG_EZ_RADAR_OTA_VERSION_PREFIX "Application Version:"
#endif
#ifdef MISSING_GPIO
#define PROP_radar_ota_sop0_gpios {0}
#define PROP_radar_ota_sop1_gpios {0}
#elif defined(RESERVED_GPIO)
#define PROP_radar_ota_sop0_gpios {&gpio1,9,0}
#define PROP_radar_ota_sop1_gpios {&gpio0,3,0}
#elif defined(LOW_POLARITY)
#define PROP_radar_ota_sop0_gpios {&gpio0,2,GPIO_ACTIVE_LOW}
#define PROP_radar_ota_sop1_gpios {&gpio0,3,0}
#elif defined(SAME_GPIO)
#define PROP_radar_ota_sop0_gpios {&gpio0,2,0}
#define PROP_radar_ota_sop1_gpios {&gpio0,2,0}
#else
#define PROP_radar_ota_sop0_gpios {&gpio0,2,0}
#define PROP_radar_ota_sop1_gpios {&gpio0,3,0}
#endif
#define GPIO_DT_SPEC_GET_OR(node,prop,otherwise) PROP_##prop
int gpio_is_ready_dt(const struct gpio_dt_spec *);
int gpio_pin_configure_dt(const struct gpio_dt_spec *,int);
int64_t k_uptime_get(void);
