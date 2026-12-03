# A program built against an installed cyplot, as a user would (CI):
#   cmake --install build --prefix <prefix>
#   cmake -S tests/install -B build-consumer -DCMAKE_PREFIX_PATH=<prefix>
#   cmake --build build-consumer && build-consumer/consumer out.png
cmake_minimum_required(VERSION 3.21)
project(cyplot_consumer LANGUAGES C)

find_package(cyplot 1.0 REQUIRED)

add_executable(consumer main.c)
target_link_libraries(consumer PRIVATE cyplot::cyplot)
