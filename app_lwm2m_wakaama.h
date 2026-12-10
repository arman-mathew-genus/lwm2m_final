#ifndef APP_LWM2M_WAKAAMA_H
#define APP_LWM2M_WAKAAMA_H

#include <stdbool.h>
#include <stdint.h>

void app_lwm2m_wakaama_process(bool network_ready,
                               uint32_t *next_timeout_ms);
void app_lwm2m_wakaama_wait(uint32_t timeout_ms);

#endif /* APP_LWM2M_WAKAAMA_H */
