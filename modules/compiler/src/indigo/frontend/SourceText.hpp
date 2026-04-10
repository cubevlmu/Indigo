/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#pragma once

#include <indigo/ast/Node.hpp>
#include <stdexcept>
#include <string>
#include <string_view>

namespace indigo {

    class SourceError final : public std::runtime_error
    {
    public:
        SourceSpan source;
        SourceError(std::string message, SourceSpan source = {})
            : std::runtime_error(std::move(message)), source(source)
        {
        }
    };

    // Consume exactly one Unicode scalar. Reject overlong encodings, surrogates,
    // truncated sequences and values beyond U+10FFFF before passing input to ANTLR.
    inline u32 nextScalar(std::string_view text, std::size_t& offset)
    {
        if (offset >= text.size())
            throw SourceError("truncated UTF-8 sequence");
        const auto first = static_cast<unsigned char>(text[offset++]);
        if (first < 0x80)
            return first;
        unsigned count;
        u32 value;
        u32 minimum;
        if (first >= 0xc2 && first <= 0xdf) {
            count = 1;
            value = first & 0x1f;
            minimum = 0x80;
        }
        else if (first >= 0xe0 && first <= 0xef) {
            count = 2;
            value = first & 0x0f;
            minimum = 0x800;
        }
        else if (first >= 0xf0 && first <= 0xf4) {
            count = 3;
            value = first & 0x07;
            minimum = 0x10000;
        }
        else {
            throw SourceError("invalid UTF-8 leading byte");
        }
        for (unsigned i = 0; i < count; ++i) {
            if (offset >= text.size())
                throw SourceError("truncated UTF-8 sequence");
            const auto byte = static_cast<unsigned char>(text[offset++]);
            if ((byte & 0xc0) != 0x80)
                throw SourceError("invalid UTF-8 continuation byte");
            value = (value << 6) | (byte & 0x3f);
        }
        if (value < minimum || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff))
            throw SourceError("invalid Unicode scalar value");
        return value;
    }

    inline void appendScalar(std::string& out, u32 value)
    {
        if (value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff))
            throw SourceError("escape is not a Unicode scalar value");
        if (value < 0x80) {
            out.push_back(static_cast<char>(value));
        }
        else if (value < 0x800) {
            out.push_back(static_cast<char>(0xc0 | (value >> 6)));
            out.push_back(static_cast<char>(0x80 | (value & 0x3f)));
        }
        else if (value < 0x10000) {
            out.push_back(static_cast<char>(0xe0 | (value >> 12)));
            out.push_back(static_cast<char>(0x80 | ((value >> 6) & 0x3f)));
            out.push_back(static_cast<char>(0x80 | (value & 0x3f)));
        }
        else {
            out.push_back(static_cast<char>(0xf0 | (value >> 18)));
            out.push_back(static_cast<char>(0x80 | ((value >> 12) & 0x3f)));
            out.push_back(static_cast<char>(0x80 | ((value >> 6) & 0x3f)));
            out.push_back(static_cast<char>(0x80 | (value & 0x3f)));
        }
    }

    inline std::string decodeQuotedLiteral(std::string_view raw)
    {
        if (raw.size() < 2 || (raw.front() != '"' && raw.front() != '\'') || raw.back() != raw.front())
            throw SourceError("invalid quoted literal");
        const auto body = raw.substr(1, raw.size() - 2);
        std::string out;
        for (std::size_t i = 0; i < body.size();) {
            if (body[i] != '\\') {
                const auto scalar = nextScalar(body, i);
                appendScalar(out, scalar);
                continue;
            }
            if (++i == body.size())
                throw SourceError("incomplete escape sequence");
            const char escape = body[i++];
            switch (escape) {
            case 'n':
                out.push_back('\n');
                break;
            case 'r':
                out.push_back('\r');
                break;
            case 't':
                out.push_back('\t');
                break;
            case '0':
                out.push_back('\0');
                break;
            case '\\':
            case '\'':
            case '"':
                out.push_back(escape);
                break;
            case 'x':
            case 'u':
            case 'U': {
                const unsigned width = escape == 'x' ? 2 : escape == 'u' ? 4 : 8;
                u32 scalar = 0;
                for (unsigned j = 0; j < width; ++j) {
                    if (i == body.size())
                        throw SourceError("incomplete hexadecimal escape");
                    const char digit = body[i++];
                    unsigned value;
                    if (digit >= '0' && digit <= '9')
                        value = digit - '0';
                    else if (digit >= 'a' && digit <= 'f')
                        value = digit - 'a' + 10;
                    else if (digit >= 'A' && digit <= 'F')
                        value = digit - 'A' + 10;
                    else
                        throw SourceError("invalid hexadecimal escape");
                    scalar = (scalar << 4) | value;
                }
                appendScalar(out, scalar);
                break;
            }
            default:
                throw SourceError("unknown escape sequence");
            }
        }
        return out;
    }

    inline u32 characterScalar(std::string_view raw)
    {
        const auto text = decodeQuotedLiteral(raw);
        std::size_t offset = 0;
        const auto value = nextScalar(text, offset);
        if (offset != text.size())
            throw SourceError("character literal must contain exactly one Unicode scalar");
        return value;
    }

} // namespace indigo
