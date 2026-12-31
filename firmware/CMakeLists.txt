cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(s3xy_multibutton)

target_sources(app PRIVATE
    src/main.c
    src/enh_btn.c
    src/button.c
)
