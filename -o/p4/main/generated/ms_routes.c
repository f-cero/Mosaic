/* generated — every entry is either a local function pointer or a proxy */
#include "ms_route.h"
#include "ms_proxy.h"

extern int ms_core_vm_svc(uint8_t op, const void *in, uint32_t n, void *out, uint32_t cap, ms_done_t done, void *ctx);
extern int ms_shell_ui_svc(uint8_t op, const void *in, uint32_t n, void *out, uint32_t cap, ms_done_t done, void *ctx);
extern int ms_storage_sd_svc(uint8_t op, const void *in, uint32_t n, void *out, uint32_t cap, ms_done_t done, void *ctx);
extern int ms_io_expander_svc(uint8_t op, const void *in, uint32_t n, void *out, uint32_t cap, ms_done_t done, void *ctx);

const ms_route_t ms_routes[] = {
  { "exec.tick", 0, 1, ms_core_vm_svc },
  { "save.store", 0, 1, ms_core_vm_svc },
  { "shell.home", 0, 1, ms_shell_ui_svc },
  { "fs.read", 0, 1, ms_storage_sd_svc },
  { "fs.write", 0, 1, ms_storage_sd_svc },
  { "fs.list", 0, 1, ms_storage_sd_svc },
  { "input.pad", 0, 1, ms_io_expander_svc },
  { "input.aux", 0, 1, ms_io_expander_svc },
  { "display.out", 2, 1, ms_proxy_display_out },
};
const unsigned ms_route_count = 9;
