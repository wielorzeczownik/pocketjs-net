from pathlib import Path

from conan.tools.files import copy, download

from conan import ConanFile


class CaCertificatesConan(ConanFile):
    name = "ca-certificates"
    # renovate: datasource=custom.mozilla-ca depName=mozilla-ca
    version = "2026.11.05"
    description = "Mozilla root certificates, curl's extract of certdata.txt"
    license = "MPL-2.0"
    url = "https://curl.se/docs/caextract.html"
    no_copy_source = True

    def source(self) -> None:
        dated_name = self.version.replace(".", "-")
        url = f"https://curl.se/ca/cacert-{dated_name}.pem"
        download(self, f"{url}.sha256", "cacert.pem.sha256")
        checksum = Path("cacert.pem.sha256").read_text().split()[0]
        download(self, url, "cacert.pem", sha256=checksum)

    def package(self) -> None:
        copy(
            self,
            "cacert.pem",
            self.source_folder,
            str(Path(self.package_folder) / "res"),
        )

    def package_info(self) -> None:
        self.cpp_info.resdirs = ["res"]
        self.cpp_info.includedirs = []
        self.cpp_info.libdirs = []
        self.cpp_info.bindirs = []
