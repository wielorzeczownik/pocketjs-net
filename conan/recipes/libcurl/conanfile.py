from pathlib import Path

from conan.tools.cmake import CMake, CMakeDeps, CMakeToolchain, cmake_layout
from conan.tools.files import copy, download, unzip

from conan import ConanFile


# The Conan Center recipe uses Autotools, which do not know the PSP.
class LibcurlPspConan(ConanFile):
    name = "libcurl"
    # renovate: datasource=custom.curl depName=curl
    version = "8.23.0"
    user = "pocketjs"
    channel = "psp"
    description = "libcurl, HTTPS only, over Mbed TLS"
    license = "curl"
    url = "https://curl.se"
    settings = "os", "arch", "compiler", "build_type"
    package_type = "static-library"
    exports = "curl-release.gpg"

    def requirements(self) -> None:
        self.requires(
            "mbedtls/3.6.8@_/_#c1f8eaf47916dcd4b18bc5d2a59ce5c5",
            transitive_headers=True,
        )
        self.requires("zlib/1.3.2#1cb806da49011867778ffb6ac7190fcb")

    def layout(self) -> None:
        cmake_layout(self, src_folder="src")

    def source(self) -> None:
        archive = f"curl-{self.version}.tar.xz"
        url = f"https://curl.se/download/{archive}"
        download(self, url, archive)
        download(self, f"{url}.asc", f"{archive}.asc")
        keyring = Path(self.recipe_folder) / "curl-release.gpg"
        # Releases are signed by the curl maintainer, so a swap fails.
        self.run(f"gpgv --keyring {keyring} {archive}.asc {archive}")
        unzip(self, archive, strip_root=True)

    def generate(self) -> None:
        mbedtls = self.dependencies["mbedtls"].cpp_info

        def library_path(name: str) -> str:
            return str(Path(mbedtls.libdir) / f"lib{name}.a")

        toolchain = CMakeToolchain(self)
        toolchain.cache_variables.update(
            {
                "BUILD_SHARED_LIBS": False,
                "BUILD_STATIC_LIBS": True,
                "BUILD_CURL_EXE": False,
                "BUILD_TESTING": False,
                "BUILD_LIBCURL_DOCS": False,
                "BUILD_MISC_DOCS": False,
                "ENABLE_CURL_MANUAL": False,
                "HTTP_ONLY": True,
                "CURL_DISABLE_PROXY": True,
                "CURL_USE_MBEDTLS": True,
                "CURL_USE_OPENSSL": False,
                "MBEDTLS_INCLUDE_DIR": mbedtls.includedir,
                "MBEDTLS_LIBRARY": library_path("mbedtls"),
                "MBEDX509_LIBRARY": library_path("mbedx509"),
                "MBEDCRYPTO_LIBRARY": library_path("mbedcrypto"),
                "CURL_ZLIB": True,
                "CURL_BROTLI": False,
                "CURL_ZSTD": False,
                "USE_NGHTTP2": False,
                "USE_LIBIDN2": False,
                "CURL_USE_LIBPSL": False,
                "CURL_USE_LIBSSH2": False,
                "ENABLE_IPV6": False,
                "ENABLE_UNIX_SOCKETS": False,
                "ENABLE_THREADED_RESOLVER": False,
                # curl would wake through pipe(), select() needs sockets.
                "CURL_DISABLE_SOCKETPAIR": True,
                "CURL_CA_BUNDLE": "none",
                "CURL_CA_PATH": "none",
                "CURL_CA_FALLBACK": False,
            }
        )
        toolchain.generate()
        CMakeDeps(self).generate()

    def build(self) -> None:
        cmake = CMake(self)
        cmake.configure()
        cmake.build()

    def package(self) -> None:
        copy(
            self,
            "COPYING",
            self.source_folder,
            str(Path(self.package_folder) / "licenses"),
        )
        CMake(self).install()

    def package_info(self) -> None:
        self.cpp_info.libs = ["curl"]
        self.cpp_info.defines = ["CURL_STATICLIB"]
