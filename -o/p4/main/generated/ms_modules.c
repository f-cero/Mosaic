/* generated */
#include "ms_module.h"
#include "ms_config.h"

extern int ms_core_vm_init(ms_ctx_t *);
extern void ms_core_vm_tick(ms_ctx_t *, uint32_t);
extern int ms_core_vm_msg(ms_ctx_t *, const ms_msg_t *);
extern int ms_shell_ui_init(ms_ctx_t *);
extern void ms_shell_ui_tick(ms_ctx_t *, uint32_t);
extern int ms_shell_ui_msg(ms_ctx_t *, const ms_msg_t *);
extern int ms_storage_sd_init(ms_ctx_t *);
extern void ms_storage_sd_tick(ms_ctx_t *, uint32_t);
extern int ms_storage_sd_msg(ms_ctx_t *, const ms_msg_t *);
extern int ms_io_expander_init(ms_ctx_t *);
extern void ms_io_expander_tick(ms_ctx_t *, uint32_t);
extern int ms_io_expander_msg(ms_ctx_t *, const ms_msg_t *);

const ms_module_t ms_modules[] = {
  { "core.vm", "1.0.0", ms_core_vm_init, ms_core_vm_tick, ms_core_vm_msg, 26000 },
  { "shell.ui", "1.0.0", ms_shell_ui_init, ms_shell_ui_tick, ms_shell_ui_msg, 30000 },
  { "storage.sd", "1.0.0", ms_storage_sd_init, ms_storage_sd_tick, ms_storage_sd_msg, 6000 },
  { "io.expander", "1.0.0", ms_io_expander_init, ms_io_expander_tick, ms_io_expander_msg, 2400 },
};
const unsigned ms_module_count = 4;
