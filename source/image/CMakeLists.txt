# rf_image — картинка в памяти (RGBA8, sRGB) и запись PNG без внешних библиотек.
# Не зависит ни от GPU, ни от окна: годится и для тестов, и для веб-версии.

add_library(rf_image
    src/png_writer.cpp)
target_include_directories(rf_image PUBLIC include)
target_link_libraries(rf_image PRIVATE rf_warnings)
