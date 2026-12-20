// SPDX-License-Identifier: GPL-3.0-or-later
//
// Imported reader fonts, the regular files of <app directory>/Fonts in name
// order. A font's name is its file name without the extension. Hidden entries
// and the "System" directory, where the macOS layout keeps downloaded fonts,
// are skipped. Downloadable fonts are not supported.
//
// import_font replaces an existing file of the same name. A missing or
// unreadable source, a directory or an empty file name is refused before
// anything is written, with a message for the page in `error`.
//
// delete_font succeeds without change for a name that is not stored or is a
// default font; false means the file exists but could not be removed.
//
// font_face_css and font_resource serve reader://font/<percent-encoded file
// name>. font_resource accepts only an exact stored file name with a ttf, otf,
// ttc, woff or woff2 extension, never a path.

#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace niratan::fonts {

// The MIME type for a stored font's extension, empty when it is not one of the
// five font extensions.
std::string_view font_mime_type(std::string_view file_name);

struct FontResource {
    std::string bytes;
    std::string mime_type;

    bool operator==(const FontResource&) const = default;
};

class FontStore {
   public:
    // In order; [0] is the delete fallback.
    static std::vector<std::string_view> default_fonts();
    static bool is_default_font(std::string_view name);

    explicit FontStore(std::filesystem::path app_directory);

    // <app directory>/Fonts.
    std::filesystem::path directory() const;

    // The stored font files in name order, creating the directory first.
    // Hidden entries, "System" and non-files are skipped.
    std::vector<std::filesystem::path> stored_fonts() const;
    // Their names, the file name without the extension.
    std::vector<std::string> stored_font_names() const;
    // The first stored file with this base name.
    std::optional<std::filesystem::path> stored_font(std::string_view name) const;

    bool import_font(const std::filesystem::path& source, std::string* error = nullptr) const;
    // A no-op (true) for a name that is not a stored font or is a default.
    bool delete_font(std::string_view name, std::string* error = nullptr) const;

    // One @font-face block per stored font, in list order.
    std::string font_face_css() const;

    std::optional<FontResource> font_resource(std::string_view file_name) const;

   private:
    std::filesystem::path app_directory_;
};

}  // namespace niratan::fonts
