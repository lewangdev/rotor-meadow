idf_component_register(
    SRCS "main.c" "flight.c" "scene.c" "terrain.c" "airframe.c" "grove.c"
         "game.c" "menu_motion.c" "paint.c" "sound.c" "valley.c" "sprites.c"
    INCLUDE_DIRS "."
    PRIV_INCLUDE_DIRS "../components/bsp/src"
    REQUIRES bsp esp_lcd esp_timer esp_hw_support esp_system nvs_flash
)
