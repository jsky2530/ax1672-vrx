set(_lu ${CMAKE_SOURCE_DIR}/references/libusb)
set(_bs ${CMAKE_SOURCE_DIR}/references/BirriaSDR)
add_library(usb_android STATIC ${_lu}/libusb/core.c ${_lu}/libusb/descriptor.c ${_lu}/libusb/hotplug.c
 ${_lu}/libusb/io.c ${_lu}/libusb/strerror.c ${_lu}/libusb/sync.c ${_lu}/libusb/os/linux_usbfs.c
 ${_lu}/libusb/os/linux_netlink.c ${_lu}/libusb/os/events_posix.c ${_lu}/libusb/os/threads_posix.c)
target_include_directories(usb_android PRIVATE ${_lu}/android ${_lu}/libusb/os PUBLIC ${_lu}/libusb)
target_link_libraries(usb_android PUBLIC log)
file(GLOB _chip_sources CONFIGURE_DEPENDS ${_bs}/src/chips/*.c)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(_usb_cached "${CMAKE_CURRENT_BINARY_DIR}/usb_stream_cached.c")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
 "${CMAKE_SOURCE_DIR}/scripts/configure-usb.py" "${_bs}/src/usb_stream.c")
execute_process(COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/scripts/configure-usb.py"
 "${_bs}/src/usb_stream.c" "${_usb_cached}" COMMAND_ERROR_IS_FATAL ANY)
add_library(birria_android STATIC device_android.c usb_android.c ${_bs}/src/io.c ${_bs}/src/stream.c
 ${_usb_cached} ${_bs}/src/decimate.c ${_chip_sources})
target_include_directories(birria_android PRIVATE ${_bs}/src PUBLIC ${_bs}/include)
target_compile_features(birria_android PRIVATE c_std_11)
target_compile_definitions(birria_android PRIVATE _POSIX_C_SOURCE=200809L VRX_USB_TIMING_CALLBACK=1)
target_link_libraries(birria_android PUBLIC usb_android)
add_library(ax1672 SHARED ${CMAKE_SOURCE_DIR}/references/fpvDROID/native/jni/dvr.cpp jni.cpp ${CMAKE_SOURCE_DIR}/native/receiver.cpp)
target_include_directories(ax1672 PRIVATE ${CMAKE_SOURCE_DIR}/native ${CMAKE_SOURCE_DIR}/references/fpvDROID/native/jni)
target_compile_options(ax1672 PRIVATE -O3 -Wall -Wextra)
target_link_libraries(ax1672 PRIVATE birria_android fpvdroid_dsp hdz_dsp vrx_combiner vrx_hdz fpvdroid_render android log)
