#ifndef EVENT_HANDLER_H
#define EVENT_HANDLER_H

#include "esp_err.h"

esp_err_t event_handler_register(void);
esp_err_t event_handler_unregister(void);

#endif // EVENT_HANDLER_H