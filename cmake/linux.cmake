# The Linux player. packaging/build-linux.sh makes an AppImage of it.
find_package(SDL2 2.32.10 EXACT CONFIG REQUIRED)
include(cmake/artwork.cmake)
add_executable(psiimodern ${player_ui_files} src/app/main.cpp src/app/entry_linux.cpp src/app/host_linux.cpp)
target_link_libraries(psiimodern PRIVATE player_storage SDL2::SDL2)
install(TARGETS psiimodern RUNTIME DESTINATION bin)
install(FILES translations/PSIIModern-pt-BR-2.psiitext DESTINATION share/psiimodern)
