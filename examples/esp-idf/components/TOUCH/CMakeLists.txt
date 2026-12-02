file(GLOB_RECURSE SOURCES "../LCD/*.c")

idf_component_register(SRCS "TOUCH.c" ${SOURCES}
                        INCLUDE_DIRS "." "../LCD")
