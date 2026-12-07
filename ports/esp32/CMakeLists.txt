idf_component_register(
  SRCS "ms_port_esp32.c"
  INCLUDE_DIRS "include"
  REQUIRES esp_lcd driver esp_wifi nvs_flash fatfs sdmmc bt)

# The composition is decided at configure time: mosaic-flash -DMS_MODULES=...
set(MS_MODULES "" CACHE STRING "comma separated module ids")
if(MS_MODULES)
  string(REPLACE "," ";" MS_MODULE_LIST "${MS_MODULES}")
  foreach(m ${MS_MODULE_LIST})
    string(REPLACE "." "_" def "MS_MODULE_${m}")
    string(TOUPPER "${def}" def)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE ${def}=1)
  endforeach()
  target_compile_definitions(${COMPONENT_LIB} PRIVATE MS_MODULES="${MS_MODULES}")
endif()
