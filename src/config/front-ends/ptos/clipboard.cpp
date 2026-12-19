#include "ptos.h"

#include <MemoryMgr.h>
#include <util/macstrings.h>
#include <vdi_charmap.h>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <algorithm>
#include <array>
#include <cerrno>
#include <cstring>

namespace Executor
{
namespace
{

constexpr size_t maxTextBytes = 1024 * 1024;
constexpr auto gemScrapRecord = "V:/ram/AESSCRP.DAT";

class ScrapFile
{
public:
    explicit ScrapFile(int fd) : fd(fd) {}
    ~ScrapFile()
    {
        if(fd >= 0)
            close(fd);
    }

    ScrapFile(const ScrapFile&) = delete;
    ScrapFile& operator=(const ScrapFile&) = delete;
    const int fd;
};

std::string gemScrapPath()
{
    // The pinned libaes stores the scrp_read/scrp_write directory as a
    // boot-scoped 128-byte string. ParaMac's static ELF uses its own CUIS
    // endpoint and has no AES global array.
    const ScrapFile file(open(gemScrapRecord, O_RDONLY | O_DENYW));
    std::array<char, 128> record{};
    if(file.fd < 0 || read(file.fd, record.data(), record.size()) != record.size())
        return {};
    const auto end = std::find(record.begin(), record.end(), '\0');
    if(end == record.begin() || end == record.end())
        return {};

    std::string path(record.begin(), end);
    struct stat status{};
    if(!std::filesystem::path(path).is_absolute() || stat(path.c_str(), &status) != 0 ||
       !S_ISDIR(status.st_mode))
        return {};
    if(path.back() != '/' && path.back() != '\\')
        path += '/';
    return path + "SCRAP.TXT";
}

std::optional<std::string> readText(const std::string& path)
{
    const ScrapFile file(open(path.c_str(), O_RDONLY | O_DENYW));
    if(file.fd < 0)
        return errno == ENOENT ? std::optional<std::string>("") : std::nullopt;
    struct stat status{};
    if(fstat(file.fd, &status) != 0 || !S_ISREG(status.st_mode) ||
       status.st_size < 0 || status.st_size > maxTextBytes)
        return std::nullopt;

    std::string data(static_cast<size_t>(status.st_size), '\0');
    size_t readBytes = 0;
    while(readBytes < data.size())
    {
        const auto count = read(file.fd, data.data() + readBytes, data.size() - readBytes);
        if(count < 0 && errno == EINTR)
            continue;
        if(count <= 0)
            return std::nullopt;
        readBytes += count;
    }
    return data;
}

bool writeText(const std::string& path, std::string_view data)
{
    const ScrapFile file(open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_DENYRW, 0666));
    if(file.fd < 0)
        return false;
    while(!data.empty())
    {
        const auto count = write(file.fd, data.data(), data.size());
        if(count < 0 && errno == EINTR)
            continue;
        if(count <= 0)
            return false;
        data.remove_prefix(count);
    }
    return true;
}

std::string encodeText(mac_string_view text)
{
    std::string encoded;
    for(auto character : toUnicode(text))
    {
        if(character == U'\r' || character == U'\n')
            encoded += "\r\n";
        else if(character < 0x7f)
            encoded += char(character);
        else
        {
            const auto code = vdi_unicode_to_atari(character);
            encoded += code < 0 ? '?' : char(code);
        }
    }
    return encoded;
}

mac_string decodeText(std::string_view text)
{
    std::u32string decoded;
    bool afterCR = false;
    for(unsigned char character : text)
    {
        if(character == '\r' || (character == '\n' && !afterCR))
            decoded += U'\r';
        else if(character != '\n')
            decoded += character < 0x7f ? character : vdi_atari_to_unicode(character);
        afterCR = character == '\r';
    }
    return toMacRoman(decoded);
}

}

void PtosVideoDriver::putScrap(OSType type, LONGINT length, char* data, int)
{
    if(type != "TEXT"_4 || length < 0 || length > maxTextBytes)
        return;
    auto path = gemScrapPath();
    if(path.empty())
        return;
    auto encoded = encodeText({reinterpret_cast<const unsigned char*>(data), static_cast<size_t>(length)});
    if(encoded.size() <= maxTextBytes && writeText(path, encoded))
        publishedScrap_ = {std::move(path), std::move(encoded)};
}

LONGINT PtosVideoDriver::getScrap(OSType type, Handle handle)
{
    if(type != "TEXT"_4)
        return -1;
    const auto path = gemScrapPath();
    if(path.empty())
        return -1;
    const auto bytes = readText(path);
    if(!bytes)
        return -1;
    if(path == publishedScrap_.path && *bytes == publishedScrap_.bytes)
        return -1; // Use the local scrap while our publication is current.
    publishedScrap_ = {};

    const auto text = decodeText(*bytes);
    ReallocateHandle(handle, static_cast<Size>(text.size()));
    if(LM(MemErr) != noErr)
        return -1;
    if(!text.empty())
        std::memcpy(*handle, text.data(), text.size());
    return static_cast<LONGINT>(text.size());
}

}
