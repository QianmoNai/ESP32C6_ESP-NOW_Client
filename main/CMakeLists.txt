idf_component_register(SRCS "hello_world_main.c"
                        "wifi_manager.c"
                        "event_handler.c"
                        "udp_comm.c"
                        "udp_task.c"
                    PRIV_REQUIRES spi_flash esp_wifi esp_netif esp_event nvs_flash
                    INCLUDE_DIRS "")