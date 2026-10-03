#ifndef SCOPE_UI_H
#define SCOPE_UI_H

#include <stdint.h>

/* All UI operations must run on the main thread. */
int scope_ui_init(void);
void scope_ui_append(int32_t millivolts);
void scope_ui_reset(void);
void scope_ui_render(void);

#endif
