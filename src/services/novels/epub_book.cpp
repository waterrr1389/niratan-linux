// SPDX-License-Identifier: GPL-3.0-or-later

#include "epub_book.h"
#include "epub_book_internal.h"

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QXmlStreamAttributes>
#include <QXmlStreamReader>

#include <zip.h>

#include <cctype>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace niratan::novels {

namespace detail {

void set_error(std::string* error, std::string message) {
    if (error != nullptr) {
        *error = std::move(message);
    }
}

QString attribute_value(const QXmlStreamAttributes& attributes, const QString& name) {
    return attributes.value(name).toString();
}

QByteArray trimmed_xml(const std::string& xml) {
    const std::size_t start = xml.find_first_not_of("\t\n\r ");
    return start == std::string::npos ? QByteArray() : QByteArray::fromStdString(xml.substr(start));
}

}  // namespace detail

namespace {

using detail::attribute_value;
using detail::parse_nav;
using detail::parse_ncx;
using detail::resolve_href;
using detail::set_error;
using detail::trimmed_xml;

// Entries are located by their container path, so names are kept in the
// archive's own encoding and never percent-encoded.
constexpr std::string_view kContainerEntry = "META-INF/container.xml";

struct ManifestItem {
    std::string id;
    std::string href;
    std::string media_type;
    std::string properties;
    std::string fallback;
};

constexpr std::string_view kXhtmlMediaType = "application/xhtml+xml";
constexpr std::string_view kSvgMediaType = "image/svg+xml";

// A direct dc:creator child of <metadata>, keyed as AEXML keys attributes:
// by qualified name.
struct Creator {
    QString id;
    QString role;
    QString text;
};

// A direct <meta property="role"> child of <metadata>.
struct RoleMeta {
    QString refines;
    QString value;
};

// Hoshi Reader EPUBMetadataParser.parse: the first creator that is an author
// by opf:role or by a refining role meta, else the first creator.
const Creator* chosen_creator(const std::vector<Creator>& creators,
                              const std::vector<RoleMeta>& roles) {
    for (const Creator& creator : creators) {
        const QString refines = QLatin1Char('#') + creator.id;
        if (creator.role == QLatin1String("aut")) {
            return &creator;
        }
        for (const RoleMeta& role : roles) {
            if (role.refines == refines && role.value == QLatin1String("aut")) {
                return &creator;
            }
        }
    }
    return creators.empty() ? nullptr : &creators.front();
}

QString qualified_attribute(const QXmlStreamAttributes& attributes, QLatin1String name) {
    for (const QXmlStreamAttribute& attribute : attributes) {
        if (attribute.qualifiedName() == name) {
            return attribute.value().toString();
        }
    }
    return QString();
}

// An itemref with the linear attribute's reading:
// (item.attributes["linear"] ?? "yes") == "yes".
struct SpineReference {
    std::string idref;
    bool linear = true;
};

// The package contents before they are moved into EpubBook::Impl, which is
// private and therefore cannot be named by these helpers.
struct Package {
    EpubMetadata metadata;
    std::vector<EpubManifestItem> manifest;
    std::vector<EpubSpineItem> spine;
    std::vector<EpubTocEntry> toc;
    std::vector<EpubGuideReference> guide;
};

bool has_property(std::string_view properties, std::string_view token) {
    std::size_t position = 0;
    while (position < properties.size()) {
        while (position < properties.size() &&
               std::isspace(static_cast<unsigned char>(properties[position])) != 0) {
            ++position;
        }
        const std::size_t begin = position;
        while (position < properties.size() &&
               std::isspace(static_cast<unsigned char>(properties[position])) == 0) {
            ++position;
        }
        if (properties.substr(begin, position - begin) == token) {
            return true;
        }
    }
    return false;
}

}  // namespace

namespace {

bool read_entry(zip_t* zip, const std::string& name, std::string* data) {
    zip_stat_t stat{};
    if (zip_stat(zip, name.c_str(), 0, &stat) != 0 || (stat.valid & ZIP_STAT_SIZE) == 0) {
        return false;
    }
    zip_file_t* file = zip_fopen(zip, name.c_str(), 0);
    if (file == nullptr) {
        return false;
    }

    std::string buffer(static_cast<std::size_t>(stat.size), '\0');
    zip_uint64_t offset = 0;
    while (offset < stat.size) {
        const zip_int64_t read = zip_fread(file, buffer.data() + offset, stat.size - offset);
        if (read <= 0) {
            break;
        }
        offset += static_cast<zip_uint64_t>(read);
    }
    const bool complete = offset == stat.size;
    zip_fclose(file);
    if (!complete) {
        return false;
    }
    *data = std::move(buffer);
    return true;
}

bool parse_container(const std::string& xml, std::string* rootfile, std::string* error) {
    QXmlStreamReader reader(trimmed_xml(xml));
    while (!reader.atEnd()) {
        if (reader.readNext() != QXmlStreamReader::StartElement) {
            continue;
        }
        if (reader.name() != QLatin1String("rootfile")) {
            continue;
        }
        const QString full_path = attribute_value(reader.attributes(), QStringLiteral("full-path"));
        if (full_path.isEmpty()) {
            set_error(error, "META-INF/container.xml has a rootfile without a full-path");
            return false;
        }
        *rootfile = full_path.toStdString();
        return true;
    }
    if (reader.hasError()) {
        set_error(error,
                  "cannot parse META-INF/container.xml: " + reader.errorString().toStdString());
        return false;
    }
    set_error(error, "META-INF/container.xml has no rootfile");
    return false;
}

bool parse_opf(zip_t* zip, const std::string& xml, const std::string& package_dir, Package* package,
               std::string* error) {
    std::vector<ManifestItem> manifest;
    std::unordered_map<std::string, std::size_t> manifest_index;
    std::vector<SpineReference> spine_references;
    std::string cover_id;
    std::string spine_toc_id;
    std::vector<Creator> creators;
    std::vector<RoleMeta> roles;

    QXmlStreamReader reader(trimmed_xml(xml));
    QStringList stack;
    while (!reader.atEnd()) {
        switch (reader.readNext()) {
            case QXmlStreamReader::StartElement: {
                const QString name = reader.name().toString();
                const QXmlStreamAttributes attributes = reader.attributes();
                const bool in_metadata =
                    !stack.isEmpty() && stack.last() == QLatin1String("metadata");

                if (in_metadata &&
                    (name == QLatin1String("title") || name == QLatin1String("creator") ||
                     name == QLatin1String("language"))) {
                    const QString text =
                        reader.readElementText(QXmlStreamReader::IncludeChildElements);
                    if (name == QLatin1String("title")) {
                        if (package->metadata.title.empty() && !text.isEmpty()) {
                            package->metadata.title = text.toStdString();
                        }
                    } else if (name == QLatin1String("creator")) {
                        creators.push_back(Creator{
                            qualified_attribute(attributes, QLatin1String("id")),
                            qualified_attribute(attributes, QLatin1String("opf:role")), text});
                    } else if (!package->metadata.language.has_value() && !text.isEmpty()) {
                        package->metadata.language = text.toStdString();
                    }
                    continue;
                }
                if (in_metadata && name == QLatin1String("meta") &&
                    attribute_value(attributes, QStringLiteral("name")) == QLatin1String("cover")) {
                    const QString content = attribute_value(attributes, QStringLiteral("content"));
                    if (cover_id.empty() && !content.isEmpty()) {
                        cover_id = content.toStdString();
                    }
                }
                if (in_metadata && name == QLatin1String("meta") &&
                    qualified_attribute(attributes, QLatin1String("property")) ==
                        QLatin1String("role")) {
                    // AEXML trims an element's value.
                    const QString value =
                        reader.readElementText(QXmlStreamReader::IncludeChildElements).trimmed();
                    roles.push_back(
                        RoleMeta{qualified_attribute(attributes, QLatin1String("refines")), value});
                    continue;
                }
                if (!stack.isEmpty() && stack.last() == QLatin1String("manifest") &&
                    name == QLatin1String("item")) {
                    ManifestItem item;
                    item.id = attribute_value(attributes, QStringLiteral("id")).toStdString();
                    item.href = attribute_value(attributes, QStringLiteral("href")).toStdString();
                    item.media_type =
                        attribute_value(attributes, QStringLiteral("media-type")).toStdString();
                    item.properties =
                        attribute_value(attributes, QStringLiteral("properties")).toStdString();
                    item.fallback =
                        attribute_value(attributes, QStringLiteral("fallback")).toStdString();
                    if (!item.id.empty() && !item.href.empty()) {
                        if (manifest_index.emplace(item.id, manifest.size()).second) {
                            if (const auto href = resolve_href(item.href, package_dir)) {
                                const auto prefix = package_dir.empty() ? "" : package_dir + "/";
                                const auto clean = href->substr(0, href->find('#'));
                                package->manifest.push_back({item.id, clean,
                                                             clean.starts_with(prefix)
                                                                 ? clean.substr(prefix.size())
                                                                 : clean,
                                                             item.media_type, item.properties});
                            }
                        }
                        manifest.push_back(std::move(item));
                    }
                }
                if (name == QLatin1String("spine")) {
                    const QString toc = attribute_value(attributes, QStringLiteral("toc"));
                    if (spine_toc_id.empty() && !toc.isEmpty()) {
                        spine_toc_id = toc.toStdString();
                    }
                }
                if (!stack.isEmpty() && stack.last() == QLatin1String("spine") &&
                    name == QLatin1String("itemref")) {
                    const QString idref = attribute_value(attributes, QStringLiteral("idref"));
                    if (!idref.isEmpty()) {
                        const bool linear = !attributes.hasAttribute(QStringLiteral("linear")) ||
                            attribute_value(attributes, QStringLiteral("linear")) ==
                                QLatin1String("yes");
                        spine_references.push_back(SpineReference{idref.toStdString(), linear});
                    }
                }
                if (!stack.isEmpty() && stack.last() == QLatin1String("guide") &&
                    name == QLatin1String("reference") &&
                    attributes.hasAttribute(QStringLiteral("type")) &&
                    attributes.hasAttribute(QStringLiteral("href"))) {
                    package->guide.push_back(EpubGuideReference{
                        attribute_value(attributes, QStringLiteral("type")).toStdString(),
                        attribute_value(attributes, QStringLiteral("href")).toStdString()});
                }
                stack.push_back(name);
                break;
            }
            case QXmlStreamReader::EndElement:
                if (!stack.isEmpty()) {
                    stack.removeLast();
                }
                break;
            default:
                break;
        }
    }

    if (reader.hasError()) {
        set_error(error,
                  "cannot parse the package document: " + reader.errorString().toStdString());
        return false;
    }

    for (const SpineReference& reference : spine_references) {
        const auto found = manifest_index.find(reference.idref);
        if (found == manifest_index.end()) {
            continue;
        }
        const ManifestItem* item = &manifest[found->second];
        // Hoshi Reader EPUBSpineParser.parse: a non-XHTML item with an XHTML
        // fallback reads as the fallback, one level only.
        if (item->media_type != kXhtmlMediaType && !item->fallback.empty()) {
            const auto fallback = manifest_index.find(item->fallback);
            if (fallback != manifest_index.end() &&
                manifest[fallback->second].media_type == kXhtmlMediaType) {
                item = &manifest[fallback->second];
            }
        }
        const std::optional<std::string> href = resolve_href(item->href, package_dir);
        if (!href.has_value()) {
            continue;
        }
        package->spine.push_back(EpubSpineItem{item->id, *href, item->media_type, item->href,
                                               item->properties, reference.linear});
    }

    if (const Creator* creator = chosen_creator(creators, roles);
        creator != nullptr && !creator->text.isEmpty()) {
        package->metadata.author = creator->text.toStdString();
    }

    const ManifestItem* cover = nullptr;
    for (const ManifestItem& item : manifest) {
        if (has_property(item.properties, "cover-image") && item.media_type != kSvgMediaType) {
            cover = &item;
            break;
        }
    }
    if (cover == nullptr && !cover_id.empty()) {
        const auto found = manifest_index.find(cover_id);
        if (found != manifest_index.end()) {
            cover = &manifest[found->second];
        }
    }
    if (cover != nullptr) {
        package->metadata.cover_href = resolve_href(cover->href, package_dir);
    }

    const ManifestItem* nav = nullptr;
    for (const ManifestItem& item : manifest) {
        if (has_property(item.properties, "nav")) {
            nav = &item;
            break;
        }
    }
    if (nav != nullptr) {
        const std::optional<std::string> href = resolve_href(nav->href, package_dir);
        if (href.has_value()) {
            std::string data;
            if (!read_entry(zip, *href, &data)) {
                set_error(error, "cannot read the navigation document " + *href);
                return false;
            }
            if (!parse_nav(data, package_dir, &package->toc, error)) {
                return false;
            }
        }
    } else if (!spine_toc_id.empty()) {
        const auto found = manifest_index.find(spine_toc_id);
        if (found != manifest_index.end()) {
            const std::optional<std::string> href =
                resolve_href(manifest[found->second].href, package_dir);
            if (href.has_value()) {
                std::string data;
                if (!read_entry(zip, *href, &data)) {
                    set_error(error, "cannot read the NCX document " + *href);
                    return false;
                }
                if (!parse_ncx(data, package_dir, &package->toc, error)) {
                    return false;
                }
            }
        }
    }

    return true;
}

}  // namespace

struct EpubBook::Impl {
    zip_t* zip = nullptr;
    EpubMetadata metadata;
    std::vector<EpubManifestItem> manifest;
    std::vector<EpubSpineItem> spine;
    std::vector<EpubTocEntry> toc;
    std::vector<EpubGuideReference> guide;

    Impl() = default;
    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;

    ~Impl() {
        if (zip != nullptr) {
            (void)zip_close(zip);
        }
    }
};

EpubBook::EpubBook(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}

EpubBook::EpubBook(EpubBook&& other) noexcept = default;
EpubBook& EpubBook::operator=(EpubBook&& other) noexcept = default;
EpubBook::~EpubBook() = default;

std::optional<EpubBook> EpubBook::open(const std::filesystem::path& path, std::string* error) {
    const std::string file_name = path.string();
    int zip_error = 0;
    zip_t* zip = zip_open(file_name.c_str(), ZIP_RDONLY, &zip_error);
    if (zip == nullptr) {
        zip_error_t detail;
        zip_error_init_with_code(&detail, zip_error);
        set_error(error, std::string("cannot open EPUB: ") + zip_error_strerror(&detail));
        zip_error_fini(&detail);
        return std::nullopt;
    }

    std::unique_ptr<Impl> impl = std::make_unique<Impl>();
    impl->zip = zip;

    std::string container;
    if (!read_entry(impl->zip, std::string(kContainerEntry), &container)) {
        set_error(error, "EPUB is missing META-INF/container.xml");
        return std::nullopt;
    }

    std::string rootfile;
    if (!parse_container(container, &rootfile, error)) {
        return std::nullopt;
    }

    std::string package_xml;
    if (!read_entry(impl->zip, rootfile, &package_xml)) {
        set_error(error, "EPUB is missing the package document " + rootfile);
        return std::nullopt;
    }

    const std::string package_dir = std::filesystem::path(rootfile).parent_path().generic_string();
    Package package;
    if (!parse_opf(impl->zip, package_xml, package_dir, &package, error)) {
        return std::nullopt;
    }

    impl->metadata = std::move(package.metadata);
    impl->manifest = std::move(package.manifest);
    impl->spine = std::move(package.spine);
    impl->toc = std::move(package.toc);
    impl->guide = std::move(package.guide);
    return EpubBook(std::move(impl));
}

const EpubMetadata& EpubBook::metadata() const {
    return impl_->metadata;
}

const std::vector<EpubManifestItem>& EpubBook::manifest() const {
    return impl_->manifest;
}

const std::vector<EpubSpineItem>& EpubBook::spine() const {
    return impl_->spine;
}

const std::vector<EpubTocEntry>& EpubBook::toc() const {
    return impl_->toc;
}

const std::vector<EpubGuideReference>& EpubBook::guide() const {
    return impl_->guide;
}

std::optional<std::string> EpubBook::read(std::string_view href) const {
    const std::string name(href.substr(0, href.find('#')));
    if (name.empty()) {
        return std::nullopt;
    }
    std::string data;
    if (!read_entry(impl_->zip, name, &data)) {
        return std::nullopt;
    }
    return data;
}

}  // namespace niratan::novels
