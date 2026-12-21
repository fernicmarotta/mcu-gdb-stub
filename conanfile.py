import os

from conan import ConanFile
from conan.tools.cmake import CMake, CMakeToolchain, cmake_layout


class McuGdbStubConan(ConanFile):
    name = "mcu-gdb-stub"
    version = "1.0.0.0-8681a27"
    description = "Gdb Stub for Micrcontrollers"
    license = "Apache-2.0"
    topics = ("gdb", "gdbstub", "debugger", "embedded", "cortex-m", "rtos")

    # Precompiled for the profile's toolchain; kernel views ship as sources
    # under share/ and are compiled by the consumer against its RTOS headers.
    package_type = "static-library"
    settings = "os", "arch", "compiler", "build_type"
    exports_sources = ("CMakeLists.txt", "LICENSE", "cmake/*", "inc/*", "core/*", "arch/*",
                       "target/*", "transport/*", "kernel/*", "third_party/*")

    def configure(self):
        # Pure C library
        self.settings.rm_safe("compiler.libcxx")
        self.settings.rm_safe("compiler.cppstd")

    def layout(self):
        cmake_layout(self)

    def generate(self):
        CMakeToolchain(self).generate()

    def build(self):
        cmake = CMake(self)
        cmake.configure()
        cmake.build()

    def package(self):
        CMake(self).install()

    def package_info(self):
        # Consumers use our own config (it also provides mcu_gdb_stub_add_kernel_view)
        self.cpp_info.set_property("cmake_find_mode", "none")
        self.cpp_info.builddirs = [os.path.join("lib", "cmake", "mcu-gdb-stub")]
        self.cpp_info.libs = ["mcu-gdb-stub"]
