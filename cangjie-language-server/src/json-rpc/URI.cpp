// Copyright (c) Huawei Technologies Co., Ltd. 2025. All rights reserved.
// This source file is part of the Cangjie project, licensed under Apache-2.0
// with Runtime Library Exception.
//
// See https://cangjie-lang.cn/pages/LICENSE for license information.

#include "URI.h"
#include "../languageserver/common/Utils.h"

namespace ark {
static bool ShouldEscape(unsigned char c)
{
    // Unreserved characters.
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9')) {
        return false;
    }
    switch (c) {
        case '-':
        case '_':
        case '.':
        case '~':
        case '/': // '/' is only reserved when parsing.
            return false;
        // ':' should return true as our moveFile data'll be compared with vscode.URI %3A
        // eg: editor.document.uri.toString() == docEdit.textDocument.uri
        default:
            return true;
    }
}

static char Hexdigit(unsigned x)
{
    const unsigned char hexChar = 'A';
    const unsigned numRange = 10;
    // num => char: 0-9 => 0-9; 10- => a=>f
    unsigned int res;
    if (x < numRange) {
        res = static_cast<unsigned int>('0') + static_cast<unsigned int>(x);
    } else {
        res = static_cast<unsigned int>(hexChar) + static_cast<unsigned int>(x - numRange);
    }
    return static_cast<char>(res);
}

static std::optional<unsigned> HexDigitValue(char c)
{
    if (c >= '0' && c <= '9') {
        return static_cast<unsigned>(static_cast<int>(c) - static_cast<int>('0'));
    } else if (c >= 'a' && c <= 'f') {
        return static_cast<unsigned>(static_cast<int>(c) - static_cast<int>('a')) + 10U;
    } else if (c >= 'A' && c <= 'F') {
        return static_cast<unsigned>(static_cast<int>(c) - static_cast<int>('A')) + 10U;
    } else {
        return std::nullopt;
    }
}

static bool IsHexDigit(char c)
{
    return HexDigitValue(c).has_value();
}

static std::optional<uint8_t> HexFromNibbles(char msb, char lsb)
{
    auto opt1 = HexDigitValue(msb);
    auto opt2 = HexDigitValue(lsb);
    if (!opt1.has_value() || !opt2.has_value()) {
        return std::nullopt;
    }
    return static_cast<uint8_t>((opt1.value() << HEXADECIMAL_SHIFT_BITS) | opt2.value());
}

static void PercentEncode(std::string content, std::string &out)
{
    for (auto it = content.begin(); it != content.end(); ++it) {
        if (ShouldEscape(static_cast<unsigned char>(*it))) {
            out.push_back('%');
            out.push_back(Hexdigit(static_cast<unsigned char>(*it) / HEXADECIMAL)); // Hexadecimal
            out.push_back(Hexdigit(static_cast<unsigned char>(*it) % HEXADECIMAL));
        } else {
            out.push_back(*it);
        }
    }
}

static std::string PercentDecode(std::string content)
{
    std::string result;
    auto e = content.end();
    for (auto it = content.begin(); it != e; ++it) {
        if (*it != '%') {
            result += *it;
            continue;
        }
        if (e - it > URI_SECOND_POS && IsHexDigit(*(it + 1)) &&
            IsHexDigit(*(it + URI_SECOND_POS))) {
            // Get the character on certain position
            auto hexValue = HexFromNibbles(*(it + 1), *(it + URI_SECOND_POS));
            if (hexValue.has_value()) {
                result.push_back(static_cast<char>(hexValue.value()));
                it += URI_SECOND_POS;
            } else {
                result.push_back(*it);
            }
        } else {
            result.push_back(*it);
        }
    }
    return result;
}

std::string URI::GetAbsolutePath(std::string bodyPath)
{
    if (bodyPath.find_first_of(CONSTANTS::SLASH()) != 0) {
        return "File scheme: expect body to be an absolute path starting with '/': " + bodyPath;
    }
    // For Windows paths e.g. /X:
    if (bodyPath.length() > URI_SECOND_POS && bodyPath[0] == '/' && bodyPath[URI_SECOND_POS] == ':') {
        // Get the character on certain position
        bodyPath = bodyPath.substr(1);
    }
    return bodyPath;
}

inline std::string PathToGBK(const std::string &originStr)
{
    auto strGBK = originStr;
#ifdef _WIN32
    strGBK = NormalizeStringToGBK(strGBK);
#endif
    return strGBK;
}
inline std::string PathToUtf8(const std::string &originStr)
{
    auto strUTF8 = originStr;
#ifdef _WIN32
    strUTF8 = Cangjie::StringConvertor::NormalizeStringToUTF8(strUTF8).value();
#endif
    return strUTF8;
}

URI URI::URIFromAbsolutePath(const std::string absolutePath)
{
    auto path = ark::PathWindowsToLinux(absolutePath);
    std::string uriBody;
    // For Windows paths e.g. X:
    if (path.length() > 1 && path[1] == ':') {
        uriBody = CONSTANTS::SLASH();
    }
    uriBody += path;
    uriBody = PathToUtf8(uriBody);
    return URI("file", "", uriBody); // second arg is Authority
}

URI::URI(const std::string &scheme, const std::string &authority, const std::string &body)
    : scheme(scheme), authority(authority), body(body) {
}

std::string URI::ToString() const
{
    std::string result;
    PercentEncode(scheme, result);
    result.push_back(':');
    if (authority.empty() && body.empty()) {
        return result;
    }

    if (!authority.empty() || (!body.empty() && body[0] == '/')) {
        (void)result.append("//");
        PercentEncode(authority, result);
    }
    PercentEncode(body, result);
    return result;
}

URI URI::Parse(const std::string& origUri)
{
    URI u;
    std::string uri = origUri;

    auto pos = uri.find(':');
    if (pos == std::string::npos) {
        // error handling
        return u;
    }
    auto schemeStr = uri.substr(0, pos);
    u.scheme = PercentDecode(schemeStr);
    uri = uri.substr(pos + 1);
    // Legacy clients use file:/prefix/path for /path. Only consume the
    // prefix when there is a following path, never for file:/ or file:/a.
    const bool legacyFile = u.scheme == "file" && uri.size() > URI_SECOND_POS &&
        uri.front() == '/' && uri[1] != '/' && uri.find('/', URI_SECOND_POS) != std::string::npos;
    if (legacyFile) {
        uri.erase(0, uri.find('/', URI_SECOND_POS));
    } else if (uri.compare(0, URI_SECOND_POS, "//") == 0) {
        uri = uri.substr(URI_SECOND_POS); // URI Format file:///%d
        pos = uri.find('/');
        u.authority = PercentDecode(uri.substr(0, pos));
        uri = pos == std::string::npos ? std::string{} : uri.substr(pos);
    }
    size_t oneMb = 1024 * 1024;
    // 1MB limit
    if (uri.length() > oneMb) {
        return u;
    }
    u.body = PercentDecode(uri);
    return u;
}

std::string URI::Resolve(const URI &u)
{
    return GetAbsolutePath(u.body);
}

std::string URI::Resolve(const std::string &fileURI)
{
    auto uri = URI::Parse(fileURI);
    auto path = URI::Resolve(uri);
    return PathToGBK(path);
}
} // namespace ark
