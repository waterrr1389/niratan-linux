// SPDX-License-Identifier: GPL-3.0-or-later
//
// The EPUB tests' archive writer and container document. ZipWriter keeps
// every added entry's bytes alive until the archive is written, adds with
// ZIP_FL_OVERWRITE, and writes the archive on close() or destruction.
// container_xml is META-INF/container.xml naming one package document.

#pragma once

#include <zip.h>

#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace niratan::test {

class ZipWriter {
   public:
    explicit ZipWriter(const std::filesystem::path& path) {
        int error = 0;
        zip_ = zip_open(path.c_str(), ZIP_CREATE | ZIP_TRUNCATE, &error);
    }

    ~ZipWriter() {
        if (zip_ != nullptr) {
            zip_close(zip_);
        }
    }

    ZipWriter(const ZipWriter&) = delete;
    ZipWriter& operator=(const ZipWriter&) = delete;

    bool valid() const { return zip_ != nullptr; }

    // libzip writes the archive on zip_close; open() must see the file.
    void close() {
        if (zip_ != nullptr) {
            zip_close(zip_);
            zip_ = nullptr;
        }
    }

    void add(const std::string& name, std::string data) {
        if (zip_ == nullptr) {
            return;
        }
        storage_.push_back(std::move(data));
        std::string& stored = storage_.back();
        zip_source_t* source = zip_source_buffer(zip_, stored.data(), stored.size(), 0);
        if (source == nullptr) {
            return;
        }
        zip_file_add(zip_, name.c_str(), source, ZIP_FL_OVERWRITE);
    }

   private:
    zip_t* zip_ = nullptr;
    std::vector<std::string> storage_;
};

inline std::string container_xml(const std::string& rootfile) {
    return "<?xml version=\"1.0\"?>"
           "<container version=\"1.0\" "
           "xmlns=\"urn:oasis:names:tc:opendocument:xmlns:container\">"
           "<rootfiles><rootfile full-path=\"" +
        rootfile + "\" media-type=\"application/oebps-package+xml\"/></rootfiles></container>";
}

}  // namespace niratan::test
