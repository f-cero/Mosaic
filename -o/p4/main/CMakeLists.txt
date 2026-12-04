idf_component_register(
  SRCS "main.c"
       "generated/ms_modules.c"
       "generated/ms_routes.c"
       "generated/ms_proxy.c"
  INCLUDE_DIRS "generated"
  REQUIRES kernel core_vm shell_ui storage_sd io_expander
)
# module sources are compiled by their own components, listed in the project CMakeLists
set(MS_MODULE_DIRS
    ../modules/core.vm
    ../modules/shell.ui
    ../modules/storage.sd
    ../modules/io.expander
)
