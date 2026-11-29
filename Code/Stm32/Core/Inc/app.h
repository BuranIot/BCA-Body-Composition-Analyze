/* Command handling for the Pi protocol (proto.h) on top of meas.h */
#ifndef APP_H
#define APP_H

#define FW_MAJOR 1
#define FW_MINOR 0
#define FW_PATCH 0

void app_init(void); /* after the MX_*_Init() calls */
void app_loop(void); /* call forever */
void app_uart_irq(void);

#endif
