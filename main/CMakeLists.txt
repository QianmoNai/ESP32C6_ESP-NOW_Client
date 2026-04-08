idf_component_register(SRCS 
                        "hello_world_main.c"
                        "espnow_comm.c"
                        "espnow_task.c"
                        "Serial.c"
                    PRIV_REQUIRES spi_flash esp_wifi esp_netif esp_event nvs_flash driver
                    INCLUDE_DIRS ".")
