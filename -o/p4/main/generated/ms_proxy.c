/* generated — async proxies for services this chip does not host */
#include "ms_proxy.h"
#include "ms_bus.h"
#include "ms_config.h"

int ms_proxy_display_out(uint8_t op, const void *in, uint32_t n, void *out, uint32_t cap, ms_done_t done, void *ctx)
{
    /* to node 2 (cyd), 1 hop, 255 urgency/tick */
    return ms_bus_call(2, MS_SVC_DISPLAY_OUT, op, in, n, out, cap, done, ctx);
}
