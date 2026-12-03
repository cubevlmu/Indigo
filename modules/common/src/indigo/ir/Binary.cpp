/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by AxlumLab, All Rights Reserved. 
 */

#include "indigo/ir/Binary.hpp"
#include "indigo/ir/Validator.hpp"

#include <bit>
#include <cstring>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace indigo {


    constexpr indigo::u16 kCriticalFlag = static_cast<indigo::u16>(SectionFlags::kCritical);

    struct DecodeFailure final : std::runtime_error
    {
        std::size_t m_offset;
        DecodeFailure(std::size_t offset, std::string message)
            : std::runtime_error(std::move(message)), m_offset(offset)
        {
        }
    };

    class BinaryWriter final
    {
    public:
        std::vector<indigo::u8> m_data;

        void u8(indigo::u8 v)
        {
            m_data.push_back(v);
        }
        void u16(indigo::u16 v)
        {
            m_data.push_back(static_cast<indigo::u8>(v));
            m_data.push_back(static_cast<indigo::u8>(v >> 8));
        }
        void u32(indigo::u32 v)
        {
            for (unsigned i = 0; i < 4; ++i)
                m_data.push_back(static_cast<indigo::u8>(v >> (i * 8)));
        }
        void u64(indigo::u64 v)
        {
            for (unsigned i = 0; i < 8; ++i)
                m_data.push_back(static_cast<indigo::u8>(v >> (i * 8)));
        }
        void uleb(indigo::u64 v)
        {
            do {
                indigo::u8 b = static_cast<indigo::u8>(v & 0x7fu);
                v >>= 7;
                if (v != 0)
                    b |= 0x80u;
                u8(b);
            } while (v != 0);
        }
        void sleb(indigo::i64 v)
        {
            bool more = true;
            while (more) {
                indigo::u8 b = static_cast<indigo::u8>(v & 0x7f);
                const bool sign = (b & 0x40u) != 0;
                v >>= 7;
                more = !((v == 0 && !sign) || (v == -1 && sign));
                if (more)
                    b |= 0x80u;
                u8(b);
            }
        }
        void bytes(std::string_view s)
        {
            m_data.insert(m_data.end(), s.begin(), s.end());
        }
        void append(std::span<const indigo::u8> bytes)
        {
            m_data.insert(m_data.end(), bytes.begin(), bytes.end());
        }
        void align4()
        {
            while ((m_data.size() & 3u) != 0)
                m_data.push_back(0);
        }
    };

    class BinaryReader final
    {
    public:
        BinaryReader(std::span<const indigo::u8> bytes, std::size_t absoluteBase = 0)
            : m_bytes(bytes), m_base(absoluteBase)
        {
        }

        std::size_t position() const noexcept
        {
            return m_pos;
        }
        std::size_t absolutePosition() const noexcept
        {
            return m_base + m_pos;
        }
        bool eof() const noexcept
        {
            return m_pos == m_bytes.size();
        }

        indigo::u8 u8()
        {
            require(1);
            return m_bytes[m_pos++];
        }
        indigo::u16 u16()
        {
            require(2);
            const auto v =
                static_cast<indigo::u16>(m_bytes[m_pos]) | (static_cast<indigo::u16>(m_bytes[m_pos + 1]) << 8);
            m_pos += 2;
            return v;
        }
        indigo::u32 u32()
        {
            require(4);
            indigo::u32 v = 0;
            for (unsigned i = 0; i < 4; ++i)
                v |= static_cast<indigo::u32>(m_bytes[m_pos + i]) << (i * 8);
            m_pos += 4;
            return v;
        }
        indigo::u64 u64()
        {
            require(8);
            indigo::u64 v = 0;
            for (unsigned i = 0; i < 8; ++i)
                v |= static_cast<indigo::u64>(m_bytes[m_pos + i]) << (i * 8);
            m_pos += 8;
            return v;
        }
        indigo::u64 uleb()
        {
            indigo::u64 value = 0;
            unsigned shift = 0;
            for (unsigned i = 0; i < 10; ++i) {
                const auto b = u8();
                if (shift == 63 && (b & 0x7eu) != 0)
                    fail("ULEB128 overflow");
                value |= static_cast<indigo::u64>(b & 0x7fu) << shift;
                if ((b & 0x80u) == 0)
                    return value;
                shift += 7;
            }
            fail("ULEB128 is too long");
        }
        indigo::i64 sleb()
        {
            indigo::u64 value = 0;
            unsigned shift = 0;
            indigo::u8 b = 0;
            for (unsigned i = 0; i < 10; ++i) {
                b = u8();
                value |= static_cast<indigo::u64>(b & 0x7fu) << shift;
                shift += 7;
                if ((b & 0x80u) == 0) {
                    if (shift < 64 && (b & 0x40u))
                        value |= (~indigo::u64{ 0 }) << shift;
                    return static_cast<indigo::i64>(value);
                }
            }
            fail("SLEB128 is too long");
        }
        std::string bytes(std::size_t n)
        {
            require(n);
            std::string out(reinterpret_cast<const char*>(m_bytes.data() + m_pos), n);
            m_pos += n;
            return out;
        }

        [[noreturn]] void fail(std::string message) const
        {
            throw DecodeFailure(m_base + m_pos, std::move(message));
        }

    private:
        void require(std::size_t n) const
        {
            if (n > m_bytes.size() - m_pos)
                fail("truncated binary data");
        }

        std::span<const indigo::u8> m_bytes;
        std::size_t m_base = 0;
        std::size_t m_pos = 0;
    };

    template <typename IdT> void writeId(BinaryWriter& w, IdT id)
    {
        if (!id.valid())
            throw std::invalid_argument("required IR id is invalid");
        w.uleb(id.value);
    }

    template <typename IdT> void writeOptionalId(BinaryWriter& w, IdT id)
    {
        w.uleb(id.valid() ? static_cast<indigo::u64>(id.value) + 1u : 0u);
    }

    template <typename IdT> IdT readId(BinaryReader& r)
    {
        const auto v = r.uleb();
        if (v > std::numeric_limits<indigo::u32>::max())
            r.fail("IR id exceeds 32-bit range");
        return IdT{ static_cast<indigo::u32>(v) };
    }

    template <typename IdT> IdT readOptionalId(BinaryReader& r)
    {
        const auto v = r.uleb();
        if (v == 0)
            return {};
        if (v - 1 > std::numeric_limits<indigo::u32>::max())
            r.fail("optional IR id exceeds 32-bit range");
        return IdT{ static_cast<indigo::u32>(v - 1) };
    }

    static std::size_t narrowSize(indigo::u64 v, BinaryReader& r, std::string_view what)
    {
        if (v > std::numeric_limits<std::size_t>::max())
            r.fail(std::string(what) + " is too large");
        return static_cast<std::size_t>(v);
    }

    static indigo::u32 narrowU32(std::size_t v, std::string_view what)
    {
        if (v > std::numeric_limits<indigo::u32>::max())
            throw std::length_error(std::string(what) + " exceeds INDI v1 indigo::u32 file limit");
        return static_cast<indigo::u32>(v);
    }

    static bool isKnownSection(indigo::u16 raw)
    {
        return raw >= static_cast<indigo::u16>(SectionKind::kStrings) &&
            raw <= static_cast<indigo::u16>(SectionKind::kContract);
    }

    static bool opcodeHasReference(Opcode op)
    {
        switch (op) {
        case Opcode::kConst:
        case Opcode::kCall:
        case Opcode::kCallExtern:
        case Opcode::kNewObject:
        case Opcode::kGetField:
        case Opcode::kSetField:
        case Opcode::kGlobalGet:
        case Opcode::kGlobalSet:
        case Opcode::kDbQuery:
        case Opcode::kDbExec:
        case Opcode::kTxBegin:
            return true;
        default:
            return false;
        }
    }

    static void writeSpan(BinaryWriter& w, const SourceSpan& s)
    {
        w.uleb(s.begin.offset);
        w.uleb(s.begin.line);
        w.uleb(s.begin.column);
        w.uleb(s.end.offset);
        w.uleb(s.end.line);
        w.uleb(s.end.column);
    }

    static SourceSpan readSpan(BinaryReader& r)
    {
        SourceSpan s;
        s.begin.offset = static_cast<indigo::u32>(r.uleb());
        s.begin.line = static_cast<indigo::u32>(r.uleb());
        s.begin.column = static_cast<indigo::u32>(r.uleb());
        s.end.offset = static_cast<indigo::u32>(r.uleb());
        s.end.line = static_cast<indigo::u32>(r.uleb());
        s.end.column = static_cast<indigo::u32>(r.uleb());
        return s;
    }

    struct SectionBlob final
    {
        SectionKind kind;
        indigo::u16 flags = kCriticalFlag;
        indigo::u32 count = 0;
        std::vector<indigo::u8> m_data;
    };

    struct DirectoryEntry final
    {
        indigo::u16 kind = 0;
        indigo::u16 flags = 0;
        indigo::u32 offset = 0;
        indigo::u32 size = 0;
        indigo::u32 count = 0;
    };

    static void writeKey(BinaryWriter& w, const KeyDef& key)
    {
        w.uleb(key.fields.size());
        for (auto f : key.fields)
            writeId(w, f);
    }

    static KeyDef readKey(BinaryReader& r)
    {
        KeyDef key;
        const auto n = narrowSize(r.uleb(), r, "key field count");
        key.fields.reserve(n);
        for (std::size_t i = 0; i < n; ++i)
            key.fields.push_back(readId<FieldId>(r));
        return key;
    }

    static std::vector<std::string> buildStringPool(const Module& m)
    {
        std::vector<std::string> pool = m.strings;
        std::unordered_map<std::string, indigo::u32> seen;
        seen.reserve(pool.size() * 2 + m.constants.size());
        for (indigo::u32 i = 0; i < pool.size(); ++i)
            seen.try_emplace(pool[i], i);
        for (const auto& c : m.constants) {
            if (const auto* s = std::get_if<std::string>(&c.value)) {
                if (!seen.contains(*s)) {
                    const auto id = static_cast<indigo::u32>(pool.size());
                    pool.push_back(*s);
                    seen.emplace(*s, id);
                }
            }
        }
        return pool;
    }

    static indigo::u32 stringValueId(const std::vector<std::string>& pool, std::string_view value)
    {
        for (indigo::u32 i = 0; i < pool.size(); ++i)
            if (pool[i] == value)
                return i;
        throw std::logic_error("binary string pool is inconsistent");
    }

    static void requireString(const Module& m, StringId id)
    {
        if (!id.valid() || id.value >= m.strings.size())
            throw std::invalid_argument("IR contains invalid StringId");
    }

    static SectionBlob encodeStrings(const std::vector<std::string>& strings)
    {
        BinaryWriter w;
        for (const auto& s : strings) {
            w.uleb(s.size());
            w.bytes(s);
        }
        return { SectionKind::kStrings,
                kCriticalFlag,
                static_cast<indigo::u32>(strings.size()),
                std::move(w.m_data) };
    }

    static SectionBlob encodeTypes(const Module& m)
    {
        BinaryWriter w;
        for (const auto& t : m.types) {
            w.u8(static_cast<indigo::u8>(t.kind));
            if (t.name.valid())
                requireString(m, t.name);
            writeOptionalId(w, t.name);
            w.uleb(t.sourceSymbolId);
            switch (t.kind) {
            case TypeKind::kNullable:
            case TypeKind::kArray:
                writeId(w, t.element);
                break;
            case TypeKind::kEnum:
                writeId(w, t.underlying);
                break;
            case TypeKind::kRecord:
                w.uleb(t.fields.size());
                for (const auto& f : t.fields) {
                    requireString(m, f.name);
                    writeId(w, f.name);
                    writeId(w, f.type);
                }
                break;
            default:
                break;
            }
        }
        return {
            SectionKind::kTypes, kCriticalFlag, static_cast<indigo::u32>(m.types.size()), std::move(w.m_data) };
    }

    static SectionBlob encodeConstants(const Module& m, const std::vector<std::string>& pool)
    {
        BinaryWriter w;
        for (const auto& c : m.constants) {
            writeId(w, c.type);
            if (std::holds_alternative<std::monostate>(c.value)) {
                w.u8(0);
            }
            else if (const auto* v = std::get_if<bool>(&c.value)) {
                w.u8(1);
                w.u8(*v ? 1 : 0);
            }
            else if (const auto* v = std::get_if<indigo::i64>(&c.value)) {
                w.u8(2);
                w.sleb(*v);
            }
            else if (const auto* v = std::get_if<indigo::u64>(&c.value)) {
                w.u8(3);
                w.uleb(*v);
            }
            else if (const auto* v = std::get_if<double>(&c.value)) {
                w.u8(4);
                w.u64(std::bit_cast<indigo::u64>(*v));
            }
            else if (const auto* v = std::get_if<std::string>(&c.value)) {
                w.u8(5);
                w.uleb(stringValueId(pool, *v));
            }
            else if (const auto* v = std::get_if<StringId>(&c.value)) {
                requireString(m, *v);
                w.u8(6);
                writeId(w, *v);
            }
        }
        return { SectionKind::kConstants,
                kCriticalFlag,
                static_cast<indigo::u32>(m.constants.size()),
                std::move(w.m_data) };
    }

    static SectionBlob encodeGlobals(const Module& m)
    {
        BinaryWriter w;
        for (const auto& g : m.globals) {
            requireString(m, g.name);
            writeId(w, g.name);
            writeId(w, g.type);
            w.u8(g.isConst ? 1 : 0);
            writeOptionalId(w, g.initializer.value_or(ConstantId{}));
        }
        return { SectionKind::kGlobals,
                kCriticalFlag,
                static_cast<indigo::u32>(m.globals.size()),
                std::move(w.m_data) };
    }

    static SectionBlob encodeExterns(const Module& m)
    {
        BinaryWriter w;
        for (const auto& e : m.externs) {
            requireString(m, e.qualifiedName);
            writeId(w, e.qualifiedName);
            writeId(w, e.returnType);
            w.uleb(e.parameterTypes.size());
            for (auto t : e.parameterTypes)
                writeId(w, t);
        }
        return { SectionKind::kExterns,
                kCriticalFlag,
                static_cast<indigo::u32>(m.externs.size()),
                std::move(w.m_data) };
    }

    static SectionBlob encodeFunctionDefs(const Module& m)
    {
        BinaryWriter w;
        for (const auto& f : m.functions) {
            requireString(m, f.name);
            writeId(w, f.name);
            writeId(w, f.returnType);
            w.u8(static_cast<indigo::u8>((f.isInit ? 1u : 0u) | (f.isExtern ? 2u : 0u)));
            w.uleb(f.parameters.size());
            for (const auto& p : f.parameters) {
                requireString(m, p.name);
                writeId(w, p.name);
                writeId(w, p.reg);
                writeId(w, p.type);
            }
            w.uleb(f.registerTypes.size());
            for (auto t : f.registerTypes)
                writeId(w, t);
            writeId(w, f.entry);
        }
        return { SectionKind::kFunctionDefs,
                kCriticalFlag,
                static_cast<indigo::u32>(m.functions.size()),
                std::move(w.m_data) };
    }

    static void encodeInstruction(BinaryWriter& w, const Instruction& i)
    {
        if (static_cast<indigo::u16>(i.opcode) > 0xffu)
            throw std::invalid_argument("INDI v1 opcode exceeds one-byte encoding");
        w.u8(static_cast<indigo::u8>(i.opcode));
        w.u8(i.result.valid() ? 1 : 0);
        if (i.result.valid()) {
            writeId(w, i.result);
            writeId(w, i.resultType);
        }
        w.uleb(i.operands.size());
        for (auto r : i.operands)
            writeId(w, r);
        if (opcodeHasReference(i.opcode))
            w.uleb(i.reference);
        if (i.opcode == Opcode::kConvert)
            w.u8(static_cast<indigo::u8>(i.conversion));
    }

    static Instruction decodeInstruction(BinaryReader& r)
    {
        Instruction i;
        const auto rawOpcode = r.u8();
        if (rawOpcode > static_cast<indigo::u8>(Opcode::kTxRollback))
            r.fail("unknown opcode");
        i.opcode = static_cast<Opcode>(rawOpcode);
        const auto flags = r.u8();
        if ((flags & ~1u) != 0)
            r.fail("unknown instruction flags");
        if ((flags & 1u) != 0) {
            i.result = readId<RegisterId>(r);
            i.resultType = readId<TypeId>(r);
        }
        const auto n = narrowSize(r.uleb(), r, "instruction operand count");
        i.operands.reserve(n);
        for (std::size_t k = 0; k < n; ++k)
            i.operands.push_back(readId<RegisterId>(r));
        if (opcodeHasReference(i.opcode)) {
            const auto ref = r.uleb();
            if (ref > std::numeric_limits<indigo::u32>::max())
                r.fail("instruction reference exceeds 32-bit range");
            i.reference = static_cast<indigo::u32>(ref);
        }
        if (i.opcode == Opcode::kConvert) {
            const auto raw = r.u8();
            if (raw > static_cast<indigo::u8>(ConversionOp::kUnderlyingToEnum))
                r.fail("unknown conversion opcode");
            i.conversion = static_cast<ConversionOp>(raw);
        }
        return i;
    }

    static void encodeTerminator(BinaryWriter& w, const Terminator& t)
    {
        if (const auto* v = std::get_if<BranchTerminator>(&t)) {
            w.u8(1);
            writeId(w, v->target);
            w.uleb(v->arguments.size());
            for (auto a : v->arguments)
                writeId(w, a);
        }
        else if (const auto* v = std::get_if<CondBranchTerminator>(&t)) {
            w.u8(2);
            writeId(w, v->condition);
            writeId(w, v->trueTarget);
            w.uleb(v->trueArguments.size());
            for (auto a : v->trueArguments)
                writeId(w, a);
            writeId(w, v->falseTarget);
            w.uleb(v->falseArguments.size());
            for (auto a : v->falseArguments)
                writeId(w, a);
        }
        else if (const auto* v = std::get_if<ReturnTerminator>(&t)) {
            w.u8(3);
            writeOptionalId(w, v->value.value_or(RegisterId{}));
        }
        else if (const auto* v = std::get_if<ThrowTerminator>(&t)) {
            w.u8(4);
            writeId(w, v->value);
        }
        else if (std::holds_alternative<UnreachableTerminator>(t)) {
            w.u8(5);
        }
        else {
            throw std::invalid_argument("cannot serialize basic block without terminator");
        }
    }

    static Terminator decodeTerminator(BinaryReader& r)
    {
        switch (r.u8()) {
        case 1: {
            BranchTerminator t;
            t.target = readId<BlockId>(r);
            const auto n = narrowSize(r.uleb(), r, "branch argument count");
            t.arguments.reserve(n);
            for (std::size_t i = 0; i < n; ++i)
                t.arguments.push_back(readId<RegisterId>(r));
            return t;
        }
        case 2: {
            CondBranchTerminator t;
            t.condition = readId<RegisterId>(r);
            t.trueTarget = readId<BlockId>(r);
            auto n = narrowSize(r.uleb(), r, "true branch argument count");
            t.trueArguments.reserve(n);
            for (std::size_t i = 0; i < n; ++i)
                t.trueArguments.push_back(readId<RegisterId>(r));
            t.falseTarget = readId<BlockId>(r);
            n = narrowSize(r.uleb(), r, "false branch argument count");
            t.falseArguments.reserve(n);
            for (std::size_t i = 0; i < n; ++i)
                t.falseArguments.push_back(readId<RegisterId>(r));
            return t;
        }
        case 3: {
            ReturnTerminator t;
            auto id = readOptionalId<RegisterId>(r);
            if (id.valid())
                t.value = id;
            return t;
        }
        case 4:
            return ThrowTerminator{ readId<RegisterId>(r) };
        case 5:
            return UnreachableTerminator{};
        default:
            r.fail("unknown terminator tag");
        }
    }

    static SectionBlob encodeFunctionCode(const Module& m)
    {
        BinaryWriter w;
        for (const auto& f : m.functions) {
            w.uleb(f.blocks.size());
            for (const auto& b : f.blocks) {
                w.uleb(b.parameters.size());
                for (const auto& p : b.parameters) {
                    writeId(w, p.reg);
                    writeId(w, p.type);
                }
                w.uleb(b.instructions.size());
                for (const auto& i : b.instructions)
                    encodeInstruction(w, i);
                encodeTerminator(w, b.terminator);
            }
        }
        return { SectionKind::kFunctionCode,
                kCriticalFlag,
                static_cast<indigo::u32>(m.functions.size()),
                std::move(w.m_data) };
    }

    static SectionBlob encodeDatabases(const Module& m)
    {
        BinaryWriter w;
        for (const auto& d : m.databases) {
            requireString(m, d.name);
            writeId(w, d.name);
            w.uleb(d.schemas.size());
            for (auto s : d.schemas)
                writeId(w, s);
            w.uleb(d.directTables.size());
            for (auto t : d.directTables)
                writeId(w, t);
        }
        return { SectionKind::kDatabases,
                kCriticalFlag,
                static_cast<indigo::u32>(m.databases.size()),
                std::move(w.m_data) };
    }

    static SectionBlob encodeSchemas(const Module& m)
    {
        BinaryWriter w;
        for (const auto& s : m.schemas) {
            requireString(m, s.name);
            writeId(w, s.database);
            writeId(w, s.name);
            w.uleb(s.tables.size());
            for (auto t : s.tables)
                writeId(w, t);
        }
        return { SectionKind::kSchemas,
                kCriticalFlag,
                static_cast<indigo::u32>(m.schemas.size()),
                std::move(w.m_data) };
    }

    static SectionBlob encodeFields(const Module& m)
    {
        BinaryWriter w;
        for (const auto& f : m.fields) {
            requireString(m, f.name);
            writeId(w, f.table);
            writeId(w, f.name);
            writeId(w, f.type);
            indigo::u8 flags = 0;
            if (f.nullable)
                flags |= 1u;
            if (f.primary)
                flags |= 2u;
            if (f.autoIncrement)
                flags |= 4u;
            if (f.unique)
                flags |= 8u;
            w.u8(flags);
            writeOptionalId(w, f.defaultValue.value_or(ConstantId{}));
        }
        return { SectionKind::kFields,
                kCriticalFlag,
                static_cast<indigo::u32>(m.fields.size()),
                std::move(w.m_data) };
    }

    static SectionBlob encodeTables(const Module& m)
    {
        BinaryWriter w;
        for (const auto& t : m.tables) {
            requireString(m, t.name);
            writeId(w, t.database);
            writeOptionalId(w, t.schema);
            writeId(w, t.name);
            writeId(w, t.entityType);
            w.uleb(t.fields.size());
            for (auto f : t.fields)
                writeId(w, f);
            w.u8(t.primaryKey ? 1 : 0);
            if (t.primaryKey)
                writeKey(w, *t.primaryKey);
            w.uleb(t.uniqueKeys.size());
            for (const auto& k : t.uniqueKeys)
                writeKey(w, k);
            w.uleb(t.foreignKeys.size());
            for (const auto& fk : t.foreignKeys) {
                w.uleb(fk.fields.size());
                for (auto f : fk.fields)
                    writeId(w, f);
                writeId(w, fk.referencedTable);
                w.uleb(fk.referencedFields.size());
                for (auto f : fk.referencedFields)
                    writeId(w, f);
            }
            w.uleb(t.indexes.size());
            for (const auto& ix : t.indexes) {
                w.u8(ix.unique ? 1 : 0);
                w.uleb(ix.fields.size());
                for (auto f : ix.fields)
                    writeId(w, f);
            }
        }
        return { SectionKind::kTables,
                kCriticalFlag,
                static_cast<indigo::u32>(m.tables.size()),
                std::move(w.m_data) };
    }

    static void encodeDbExpression(BinaryWriter& w, const DbExpression& e)
    {
        w.u8(static_cast<indigo::u8>(e.kind));
        writeId(w, e.type);
        w.uleb(e.operands.size());
        for (auto o : e.operands)
            writeId(w, o);
        switch (e.kind) {
        case DbExprKind::kParameter:
        case DbExprKind::kParameterField:
        case DbExprKind::kConstant:
        case DbExprKind::kSubquery:
            w.uleb(e.reference);
            break;
        case DbExprKind::kColumn:
            w.uleb(e.reference);
            writeId(w, e.source);
            break;
        case DbExprKind::kOuterColumn:
            w.uleb(e.reference);
            writeId(w, e.source);
            w.uleb(e.correlationDepth);
            break;
        case DbExprKind::kUnary:
            w.u8(static_cast<indigo::u8>(e.unary));
            break;
        case DbExprKind::kBinary:
            w.u8(static_cast<indigo::u8>(e.binary));
            break;
        case DbExprKind::kAggregate:
            w.u8(static_cast<indigo::u8>(e.aggregate));
            break;
        case DbExprKind::kConvert:
            w.u8(static_cast<indigo::u8>(e.conversion));
            break;
        }
    }

    static DbExpression decodeDbExpression(BinaryReader& r, indigo::u32 id)
    {
        DbExpression e;
        e.id = DbExprId{ id };
        e.kind = static_cast<DbExprKind>(r.u8());
        e.type = readId<TypeId>(r);
        const auto n = narrowSize(r.uleb(), r, "DbIR operand count");
        e.operands.reserve(n);
        for (std::size_t i = 0; i < n; ++i)
            e.operands.push_back(readId<DbExprId>(r));
        switch (e.kind) {
        case DbExprKind::kParameter:
        case DbExprKind::kParameterField:
        case DbExprKind::kConstant:
        case DbExprKind::kSubquery: {
            const auto v = r.uleb();
            if (v > std::numeric_limits<indigo::u32>::max())
                r.fail("DbIR reference exceeds 32-bit range");
            e.reference = static_cast<indigo::u32>(v);
            break;
        }
        case DbExprKind::kColumn: {
            const auto v = r.uleb();
            if (v > std::numeric_limits<indigo::u32>::max())
                r.fail("DbIR field reference exceeds 32-bit range");
            e.reference = static_cast<indigo::u32>(v);
            e.source = readId<DbSourceId>(r);
            break;
        }
        case DbExprKind::kOuterColumn: {
            const auto v = r.uleb();
            if (v > std::numeric_limits<indigo::u32>::max())
                r.fail("DbIR field reference exceeds 32-bit range");
            e.reference = static_cast<indigo::u32>(v);
            e.source = readId<DbSourceId>(r);
            e.correlationDepth = static_cast<indigo::u32>(r.uleb());
            break;
        }
        case DbExprKind::kUnary:
            e.unary = static_cast<DbUnaryOp>(r.u8());
            break;
        case DbExprKind::kBinary:
            e.binary = static_cast<DbBinaryOp>(r.u8());
            break;
        case DbExprKind::kAggregate:
            e.aggregate = static_cast<DbAggregateOp>(r.u8());
            break;
        case DbExprKind::kConvert:
            e.conversion = static_cast<DbConversionOp>(r.u8());
            break;
        default:
            r.fail("unknown DbIR expression kind");
        }
        return e;
    }

    static SectionBlob encodeDbPlans(const Module& m)
    {
        BinaryWriter w;
        for (const auto& p : m.dbPlans) {
            w.u8(static_cast<indigo::u8>(p.kind));
            w.u8(static_cast<indigo::u8>(p.resultMode));
            writeId(w, p.resultType);
            writeOptionalId(w, p.targetTable);
            w.uleb(p.parameterTypes.size());
            for (auto t : p.parameterTypes)
                writeId(w, t);
            w.uleb(p.expressions.size());
            for (const auto& e : p.expressions)
                encodeDbExpression(w, e);
            w.uleb(p.sources.size());
            for (const auto& s : p.sources) {
                writeId(w, s.table);
                w.u8(static_cast<indigo::u8>(s.join));
                writeOptionalId(w, s.on.value_or(DbExprId{}));
            }
            writeOptionalId(w, p.where.value_or(DbExprId{}));
            w.uleb(p.groupBy.size());
            for (auto e : p.groupBy)
                writeId(w, e);
            writeOptionalId(w, p.having.value_or(DbExprId{}));
            w.uleb(p.orderBy.size());
            for (const auto& o : p.orderBy) {
                writeId(w, o.expression);
                w.u8(static_cast<indigo::u8>(o.direction));
            }
            writeOptionalId(w, p.skip.value_or(DbExprId{}));
            writeOptionalId(w, p.take.value_or(DbExprId{}));
            // Mutations have no projection. Use an empty record in the v1 layout,
            // rather than trying to serialize the default invalid entity source.
            if (p.kind != DbPlanKind::kSelect) {
                w.u8(static_cast<indigo::u8>(DbProjectionKind::kRecord));
                w.uleb(0);
            }
            else {
                w.u8(static_cast<indigo::u8>(p.projection.kind));
                if (p.projection.kind == DbProjectionKind::kEntity)
                    writeId(w, p.projection.source);
                else if (p.projection.kind == DbProjectionKind::kScalar)
                    writeId(w, p.projection.scalar.value_or(DbExprId{}));
                else {
                    w.uleb(p.projection.fields.size());
                    for (const auto& f : p.projection.fields) {
                        requireString(m, f.name);
                        writeId(w, f.name);
                        writeId(w, f.expression);
                    }
                }
            }
            w.u8(p.distinct ? 1 : 0);
            w.uleb(p.assignments.size());
            for (const auto& a : p.assignments) {
                writeId(w, a.field);
                writeId(w, a.value);
            }
        }
        return { SectionKind::kDbPlans,
                kCriticalFlag,
                static_cast<indigo::u32>(m.dbPlans.size()),
                std::move(w.m_data) };
    }

    static SectionBlob encodeContract(const Module& m)
    {
        BinaryWriter w;
        w.u16(m.publicContractVersion());
        for (const auto& entry : m.exports) {
            writeId(w, entry.moduleName);
            w.u16(entry.moduleVersion.major);
            w.u16(entry.moduleVersion.minor);
            w.u16(entry.moduleVersion.patch);
            writeId(w, entry.qualifiedName);
            writeId(w, entry.function);
        }
        return { SectionKind::kContract, kCriticalFlag, narrowU32(m.exports.size(), "export count"),
                std::move(w.m_data) };
    }

    static SectionBlob encodeDebug(const Module& m)
    {
        BinaryWriter w;
        for (const auto& f : m.functions) {
            w.uleb(f.blocks.size());
            for (const auto& b : f.blocks) {
                w.uleb(b.instructions.size());
                for (const auto& i : b.instructions)
                    writeSpan(w, i.source);
            }
        }
        return { SectionKind::kDebug, 0, static_cast<indigo::u32>(m.functions.size()), std::move(w.m_data) };
    }

    static void decodeStrings(BinaryReader& r, indigo::u32 count, Module& m)
    {
        m.strings.reserve(count);
        for (indigo::u32 i = 0; i < count; ++i) {
            const auto n = narrowSize(r.uleb(), r, "string byte length");
            m.strings.push_back(r.bytes(n));
        }
    }

    static void decodeTypes(BinaryReader& r, indigo::u32 count, Module& m)
    {
        m.types.reserve(count);
        for (indigo::u32 i = 0; i < count; ++i) {
            Type t;
            const auto rawKind = r.u8();
            if (rawKind > static_cast<indigo::u8>(TypeKind::kNull))
                r.fail("unknown IR type kind");
            t.kind = static_cast<TypeKind>(rawKind);
            t.name = readOptionalId<StringId>(r);
            t.sourceSymbolId = static_cast<indigo::u32>(r.uleb());
            switch (t.kind) {
            case TypeKind::kNullable:
            case TypeKind::kArray:
                t.element = readId<TypeId>(r);
                break;
            case TypeKind::kEnum:
                t.underlying = readId<TypeId>(r);
                break;
            case TypeKind::kRecord: {
                const auto n = narrowSize(r.uleb(), r, "record field count");
                t.fields.reserve(n);
                for (std::size_t k = 0; k < n; ++k)
                    t.fields.push_back({ readId<StringId>(r), readId<TypeId>(r) });
                break;
            }
            default:
                break;
            }
            m.types.push_back(std::move(t));
        }
    }

    static void decodeConstants(BinaryReader& r, indigo::u32 count, Module& m)
    {
        m.constants.reserve(count);
        for (indigo::u32 i = 0; i < count; ++i) {
            Constant c;
            c.type = readId<TypeId>(r);
            switch (r.u8()) {
            case 0:
                c.value = std::monostate{};
                break;
            case 1:
                c.value = r.u8() != 0;
                break;
            case 2:
                c.value = r.sleb();
                break;
            case 3:
                c.value = r.uleb();
                break;
            case 4:
                c.value = std::bit_cast<double>(r.u64());
                break;
            case 5: {
                auto sid = readId<StringId>(r);
                if (sid.value >= m.strings.size())
                    r.fail("constant string pool index is out of range");
                c.value = m.strings[sid.value];
                break;
            }
            case 6:
                c.value = readId<StringId>(r);
                break;
            default:
                r.fail("unknown constant payload tag");
            }
            m.constants.push_back(std::move(c));
        }
    }

    static void decodeGlobals(BinaryReader& r, indigo::u32 count, Module& m)
    {
        m.globals.reserve(count);
        for (indigo::u32 i = 0; i < count; ++i) {
            Global g;
            g.id = GlobalId{ i };
            g.name = readId<StringId>(r);
            g.type = readId<TypeId>(r);
            g.isConst = r.u8() != 0;
            auto init = readOptionalId<ConstantId>(r);
            if (init.valid())
                g.initializer = init;
            m.globals.push_back(std::move(g));
        }
    }

    static void decodeExterns(BinaryReader& r, indigo::u32 count, Module& m)
    {
        m.externs.reserve(count);
        for (indigo::u32 i = 0; i < count; ++i) {
            ExternFunction e;
            e.id = ExternId{ i };
            e.qualifiedName = readId<StringId>(r);
            e.returnType = readId<TypeId>(r);
            const auto n = narrowSize(r.uleb(), r, "extern parameter count");
            e.parameterTypes.reserve(n);
            for (std::size_t k = 0; k < n; ++k)
                e.parameterTypes.push_back(readId<TypeId>(r));
            m.externs.push_back(std::move(e));
        }
    }

    static void decodeFunctionDefs(BinaryReader& r, indigo::u32 count, Module& m)
    {
        m.functions.reserve(count);
        for (indigo::u32 i = 0; i < count; ++i) {
            Function f;
            f.id = FunctionId{ i };
            f.name = readId<StringId>(r);
            f.returnType = readId<TypeId>(r);
            auto flags = r.u8();
            f.isInit = (flags & 1u) != 0;
            f.isExtern = (flags & 2u) != 0;
            if ((flags & ~3u) != 0)
                r.fail("unknown function flags");
            auto n = narrowSize(r.uleb(), r, "function parameter count");
            f.parameters.reserve(n);
            for (std::size_t k = 0; k < n; ++k)
                f.parameters.push_back({ readId<StringId>(r), readId<RegisterId>(r), readId<TypeId>(r) });
            n = narrowSize(r.uleb(), r, "register type count");
            f.registerTypes.reserve(n);
            for (std::size_t k = 0; k < n; ++k)
                f.registerTypes.push_back(readId<TypeId>(r));
            f.entry = readId<BlockId>(r);
            m.functions.push_back(std::move(f));
        }
    }

    static void decodeFunctionCode(BinaryReader& r, indigo::u32 count, Module& m)
    {
        if (count != m.functions.size())
            r.fail("function code count does not match function definition count");
        for (indigo::u32 fi = 0; fi < count; ++fi) {
            auto& f = m.functions[fi];
            auto n = narrowSize(r.uleb(), r, "basic block count");
            f.blocks.reserve(n);
            for (std::size_t bi = 0; bi < n; ++bi) {
                BasicBlock b;
                b.id = BlockId{ static_cast<indigo::u32>(bi) };
                auto pc = narrowSize(r.uleb(), r, "block parameter count");
                b.parameters.reserve(pc);
                for (std::size_t k = 0; k < pc; ++k)
                    b.parameters.push_back({ readId<RegisterId>(r), readId<TypeId>(r) });
                auto ic = narrowSize(r.uleb(), r, "instruction count");
                b.instructions.reserve(ic);
                for (std::size_t k = 0; k < ic; ++k)
                    b.instructions.push_back(decodeInstruction(r));
                b.terminator = decodeTerminator(r);
                f.blocks.push_back(std::move(b));
            }
        }
    }

    static void decodeDatabases(BinaryReader& r, indigo::u32 count, Module& m)
    {
        m.databases.reserve(count);
        for (indigo::u32 i = 0; i < count; ++i) {
            DatabaseDef d;
            d.id = DatabaseId{ i };
            d.name = readId<StringId>(r);
            auto n = narrowSize(r.uleb(), r, "database schema count");
            d.schemas.reserve(n);
            for (std::size_t k = 0; k < n; ++k)
                d.schemas.push_back(readId<SchemaId>(r));
            n = narrowSize(r.uleb(), r, "database direct table count");
            d.directTables.reserve(n);
            for (std::size_t k = 0; k < n; ++k)
                d.directTables.push_back(readId<TableId>(r));
            m.databases.push_back(std::move(d));
        }
    }

    static void decodeSchemas(BinaryReader& r, indigo::u32 count, Module& m)
    {
        m.schemas.reserve(count);
        for (indigo::u32 i = 0; i < count; ++i) {
            SchemaDef s;
            s.id = SchemaId{ i };
            s.database = readId<DatabaseId>(r);
            s.name = readId<StringId>(r);
            auto n = narrowSize(r.uleb(), r, "schema table count");
            s.tables.reserve(n);
            for (std::size_t k = 0; k < n; ++k)
                s.tables.push_back(readId<TableId>(r));
            m.schemas.push_back(std::move(s));
        }
    }

    static void decodeFields(BinaryReader& r, indigo::u32 count, Module& m)
    {
        m.fields.reserve(count);
        for (indigo::u32 i = 0; i < count; ++i) {
            FieldDef f;
            f.id = FieldId{ i };
            f.table = readId<TableId>(r);
            f.name = readId<StringId>(r);
            f.type = readId<TypeId>(r);
            auto flags = r.u8();
            if ((flags & ~15u) != 0)
                r.fail("unknown field flags");
            f.nullable = (flags & 1u) != 0;
            f.primary = (flags & 2u) != 0;
            f.autoIncrement = (flags & 4u) != 0;
            f.unique = (flags & 8u) != 0;
            auto d = readOptionalId<ConstantId>(r);
            if (d.valid())
                f.defaultValue = d;
            m.fields.push_back(std::move(f));
        }
    }

    static void decodeTables(BinaryReader& r, indigo::u32 count, Module& m)
    {
        m.tables.reserve(count);
        for (indigo::u32 i = 0; i < count; ++i) {
            TableDef t;
            t.id = TableId{ i };
            t.database = readId<DatabaseId>(r);
            t.schema = readOptionalId<SchemaId>(r);
            t.name = readId<StringId>(r);
            t.entityType = readId<TypeId>(r);
            auto n = narrowSize(r.uleb(), r, "table field count");
            t.fields.reserve(n);
            for (std::size_t k = 0; k < n; ++k)
                t.fields.push_back(readId<FieldId>(r));
            if (r.u8() != 0)
                t.primaryKey = readKey(r);
            n = narrowSize(r.uleb(), r, "unique key count");
            t.uniqueKeys.reserve(n);
            for (std::size_t k = 0; k < n; ++k)
                t.uniqueKeys.push_back(readKey(r));
            n = narrowSize(r.uleb(), r, "foreign key count");
            t.foreignKeys.reserve(n);
            for (std::size_t k = 0; k < n; ++k) {
                ForeignKeyDef fk;
                auto c = narrowSize(r.uleb(), r, "foreign local field count");
                fk.fields.reserve(c);
                for (std::size_t j = 0; j < c; ++j)
                    fk.fields.push_back(readId<FieldId>(r));
                fk.referencedTable = readId<TableId>(r);
                c = narrowSize(r.uleb(), r, "foreign target field count");
                fk.referencedFields.reserve(c);
                for (std::size_t j = 0; j < c; ++j)
                    fk.referencedFields.push_back(readId<FieldId>(r));
                t.foreignKeys.push_back(std::move(fk));
            }
            n = narrowSize(r.uleb(), r, "index count");
            t.indexes.reserve(n);
            for (std::size_t k = 0; k < n; ++k) {
                IndexDef ix;
                ix.unique = r.u8() != 0;
                auto c = narrowSize(r.uleb(), r, "index field count");
                ix.fields.reserve(c);
                for (std::size_t j = 0; j < c; ++j)
                    ix.fields.push_back(readId<FieldId>(r));
                t.indexes.push_back(std::move(ix));
            }
            m.tables.push_back(std::move(t));
        }
    }

    static void decodeDbPlans(BinaryReader& r, indigo::u32 count, Module& m)
    {
        m.dbPlans.reserve(count);
        for (indigo::u32 i = 0; i < count; ++i) {
            DbPlan p;
            p.id = DbPlanId{ i };
            p.kind = static_cast<DbPlanKind>(r.u8());
            p.resultMode = static_cast<DbResultMode>(r.u8());
            p.resultType = readId<TypeId>(r);
            p.targetTable = readOptionalId<TableId>(r);
            auto n = narrowSize(r.uleb(), r, "DbIR parameter count");
            p.parameterTypes.reserve(n);
            for (std::size_t k = 0; k < n; ++k)
                p.parameterTypes.push_back(readId<TypeId>(r));
            n = narrowSize(r.uleb(), r, "DbIR expression count");
            p.expressions.reserve(n);
            for (indigo::u32 k = 0; k < n; ++k)
                p.expressions.push_back(decodeDbExpression(r, k));
            n = narrowSize(r.uleb(), r, "DbIR source count");
            p.sources.reserve(n);
            for (indigo::u32 k = 0; k < n; ++k) {
                DbSource s;
                s.id = DbSourceId{ k };
                s.table = readId<TableId>(r);
                s.join = static_cast<DbJoinKind>(r.u8());
                auto on = readOptionalId<DbExprId>(r);
                if (on.valid())
                    s.on = on;
                p.sources.push_back(std::move(s));
            }
            auto opt = readOptionalId<DbExprId>(r);
            if (opt.valid())
                p.where = opt;
            n = narrowSize(r.uleb(), r, "group by count");
            p.groupBy.reserve(n);
            for (std::size_t k = 0; k < n; ++k)
                p.groupBy.push_back(readId<DbExprId>(r));
            opt = readOptionalId<DbExprId>(r);
            if (opt.valid())
                p.having = opt;
            n = narrowSize(r.uleb(), r, "order by count");
            p.orderBy.reserve(n);
            for (std::size_t k = 0; k < n; ++k)
                p.orderBy.push_back({ readId<DbExprId>(r), static_cast<DbOrderDirection>(r.u8()) });
            opt = readOptionalId<DbExprId>(r);
            if (opt.valid())
                p.skip = opt;
            opt = readOptionalId<DbExprId>(r);
            if (opt.valid())
                p.take = opt;
            p.projection.kind = static_cast<DbProjectionKind>(r.u8());
            if (p.projection.kind == DbProjectionKind::kEntity)
                p.projection.source = readId<DbSourceId>(r);
            else if (p.projection.kind == DbProjectionKind::kScalar)
                p.projection.scalar = readId<DbExprId>(r);
            else if (p.projection.kind == DbProjectionKind::kRecord) {
                n = narrowSize(r.uleb(), r, "projection field count");
                p.projection.fields.reserve(n);
                for (std::size_t k = 0; k < n; ++k)
                    p.projection.fields.push_back({ readId<StringId>(r), readId<DbExprId>(r) });
            }
            else
                r.fail("unknown DbIR projection kind");
            p.distinct = r.u8() != 0;
            n = narrowSize(r.uleb(), r, "DbIR assignment count");
            p.assignments.reserve(n);
            for (std::size_t k = 0; k < n; ++k)
                p.assignments.push_back({ readId<FieldId>(r), readId<DbExprId>(r) });
            m.dbPlans.push_back(std::move(p));
        }
    }

    static void decodeContract(BinaryReader& r, indigo::u32 count, Module& m, indigo::u8 minor)
    {
        if (r.u16() != minor)
            r.fail("unsupported public Contract schema version");
        m.exports.reserve(count);
        for (indigo::u32 i = 0; i < count; ++i) {
            const auto module = readId<StringId>(r);
            const ModuleVersion version{ r.u16(), r.u16(), r.u16() };
            const auto name = readId<StringId>(r);
            const auto function = readId<FunctionId>(r);
            m.exports.push_back({ name, function, module, version });
        }
    }

    static void decodeDebug(BinaryReader& r, indigo::u32 count, Module& m)
    {
        if (count != m.functions.size())
            r.fail("debug function count does not match function definition count");
        for (indigo::u32 fi = 0; fi < count; ++fi) {
            auto bc = narrowSize(r.uleb(), r, "debug block count");
            if (bc != m.functions[fi].blocks.size())
                r.fail("debug block count mismatch");
            for (std::size_t bi = 0; bi < bc; ++bi) {
                auto ic = narrowSize(r.uleb(), r, "debug instruction count");
                auto& inst = m.functions[fi].blocks[bi].instructions;
                if (ic != inst.size())
                    r.fail("debug instruction count mismatch");
                for (std::size_t ii = 0; ii < ic; ++ii)
                    inst[ii].source = readSpan(r);
            }
        }
    }

    static void writeFixedHeaderU16(std::vector<indigo::u8>& out, std::size_t off, indigo::u16 v)
    {
        out[off] = static_cast<indigo::u8>(v);
        out[off + 1] = static_cast<indigo::u8>(v >> 8);
    }
    static void writeFixedHeaderU32(std::vector<indigo::u8>& out, std::size_t off, indigo::u32 v)
    {
        for (unsigned i = 0; i < 4; ++i)
            out[off + i] = static_cast<indigo::u8>(v >> (i * 8));
    }

    indigo::u32 crc32(std::span<const indigo::u8> bytes) noexcept
    {
        indigo::u32 crc = 0xffffffffu;
        for (auto byte : bytes) {
            crc ^= byte;
            for (unsigned bit = 0; bit < 8; ++bit)
                crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
        }
        return ~crc;
    }

    std::vector<indigo::u8> serialize(const Module& module, const WriteOptions& options)
    {
        const auto issues = Validator{}.validate(module);
        if (!issues.empty())
            throw std::invalid_argument("cannot serialize invalid Indigo IR module: " +
                issues.front().message);

        const auto strings = buildStringPool(module);
        std::vector<SectionBlob> sections;
        sections.reserve(12 + static_cast<unsigned>(options.includeDebug) + !module.exports.empty());
        sections.push_back(encodeStrings(strings));
        sections.push_back(encodeTypes(module));
        sections.push_back(encodeConstants(module, strings));
        sections.push_back(encodeGlobals(module));
        sections.push_back(encodeExterns(module));
        sections.push_back(encodeFunctionDefs(module));
        sections.push_back(encodeFunctionCode(module));
        sections.push_back(encodeDatabases(module));
        sections.push_back(encodeSchemas(module));
        sections.push_back(encodeTables(module));
        sections.push_back(encodeFields(module));
        sections.push_back(encodeDbPlans(module));
        if (!module.exports.empty())
            sections.push_back(encodeContract(module));
        if (options.includeDebug)
            sections.push_back(encodeDebug(module));

        BinaryWriter file;
        file.m_data.resize(HeaderSize, 0);
        std::vector<DirectoryEntry> directory;
        directory.reserve(sections.size());

        for (const auto& section : sections) {
            file.align4();
            DirectoryEntry e;
            e.kind = static_cast<indigo::u16>(section.kind);
            e.flags = section.flags;
            e.offset = narrowU32(file.m_data.size(), "section offset");
            e.size = narrowU32(section.m_data.size(), "section size");
            e.count = section.count;
            file.append(section.m_data);
            directory.push_back(e);
        }

        file.align4();
        const auto directoryOffset = narrowU32(file.m_data.size(), "directory offset");
        for (const auto& e : directory) {
            file.u16(e.kind);
            file.u16(e.flags);
            file.u32(e.offset);
            file.u32(e.size);
            file.u32(e.count);
        }

        const auto fileSize = narrowU32(file.m_data.size(), "file size");
        if (directory.size() > std::numeric_limits<indigo::u16>::max())
            throw std::length_error("too many INDI sections");

        file.m_data[0] = 'I';
        file.m_data[1] = 'N';
        file.m_data[2] = 'D';
        file.m_data[3] = 'I';
        file.m_data[4] = FormatMajor;
        file.m_data[5] = static_cast<u8>(module.publicContractVersion());
        file.m_data[6] = 1; // little endian
        file.m_data[7] = options.includeDebug ? static_cast<indigo::u8>(HeaderFlags::kHasDebug) : 0;
        writeFixedHeaderU16(file.m_data, 8, static_cast<indigo::u16>(HeaderSize));
        writeFixedHeaderU16(file.m_data, 10, static_cast<indigo::u16>(directory.size()));
        writeFixedHeaderU32(file.m_data, 12, fileSize);
        writeFixedHeaderU32(file.m_data, 16, directoryOffset);
        writeFixedHeaderU32(
            file.m_data, 24, (module.formatMajor << 16u) | (module.formatMinor & 0xffffu));
        writeFixedHeaderU32(file.m_data, 28, 0);
        const auto sum = crc32(std::span<const indigo::u8>(file.m_data).subspan(HeaderSize));
        writeFixedHeaderU32(file.m_data, 20, sum);
        return file.m_data;
    }

    ReadResult deserialize(std::span<const indigo::u8> bytes)
    {
        ReadResult result;
        try {
            if (bytes.size() < HeaderSize)
                throw DecodeFailure(0, "file is smaller than the INDI header");
            BinaryReader h(bytes.first(HeaderSize));
            if (h.u8() != 'I' || h.u8() != 'N' || h.u8() != 'D' || h.u8() != 'I')
                h.fail("invalid INDI magic");
            const auto major = h.u8(), minor = h.u8(), endian = h.u8(), flags = h.u8();
            if (major != FormatMajor)
                h.fail("unsupported INDI major version");
            if (minor > FormatMinor)
                h.fail("INDI minor version is newer than this reader");
            if (endian != 1)
                h.fail("INDI v1 requires little-endian encoding");
            if ((flags & ~static_cast<indigo::u8>(HeaderFlags::kHasDebug)) != 0)
                h.fail("unknown INDI header flags");
            const auto headerSize = h.u16();
            const auto sectionCount = h.u16();
            const auto fileSize = h.u32();
            const auto directoryOffset = h.u32();
            const auto checksum = h.u32();
            const auto irVersion = h.u32();
            const auto reserved = h.u32();
            if (headerSize != HeaderSize)
                h.fail("unexpected INDI header size");
            if (reserved != 0)
                h.fail("reserved INDI header field is non-zero");
            if (fileSize != bytes.size())
                h.fail("INDI file_size does not match input size");
            if (directoryOffset % 4u != 0)
                h.fail("INDI section directory is not 4-byte aligned");
            const indigo::u64 dirEnd =
                static_cast<indigo::u64>(directoryOffset) + static_cast<indigo::u64>(sectionCount) * DirectoryEntrySize;
            if (directoryOffset < HeaderSize || dirEnd > bytes.size())
                h.fail("INDI section directory is out of range");
            if (crc32(bytes.subspan(HeaderSize)) != checksum)
                h.fail("INDI CRC32 mismatch");
            result.module.formatMajor = irVersion >> 16u;
            result.module.formatMinor = irVersion & 0xffffu;

            BinaryReader dr(bytes.subspan(directoryOffset,
                static_cast<std::size_t>(sectionCount) * DirectoryEntrySize),
                directoryOffset);
            std::unordered_map<indigo::u16, DirectoryEntry> entries;
            std::vector<std::pair<indigo::u32, indigo::u32>> ranges;
            ranges.reserve(sectionCount);
            for (indigo::u16 i = 0; i < sectionCount; ++i) {
                DirectoryEntry e;
                e.kind = dr.u16();
                e.flags = dr.u16();
                e.offset = dr.u32();
                e.size = dr.u32();
                e.count = dr.u32();
                if ((e.flags & ~kCriticalFlag) != 0)
                    dr.fail("unknown section flags");
                if (e.offset % 4u != 0)
                    dr.fail("section is not 4-byte aligned");
                const indigo::u64 end = static_cast<indigo::u64>(e.offset) + e.size;
                if (e.offset < HeaderSize || end > bytes.size())
                    dr.fail("section range is outside file");
                if (!(end <= directoryOffset || e.offset >= dirEnd))
                    dr.fail("section overlaps section directory");
                for (auto [a, b] : ranges)
                    if (!(end <= a || e.offset >= b))
                        dr.fail("sections overlap");
                ranges.emplace_back(e.offset, static_cast<indigo::u32>(end));
                if (entries.contains(e.kind))
                    dr.fail("duplicate section kind");
                if (!isKnownSection(e.kind) && (e.flags & kCriticalFlag) != 0)
                    dr.fail("unknown critical section");
                entries.emplace(e.kind, e);
            }

            const auto contract = entries.find(static_cast<indigo::u16>(SectionKind::kContract));
            if ((minor >= 1) != (contract != entries.end()))
                dr.fail("INDI minor version does not match public Contract presence");
            if (contract != entries.end() && contract->second.flags != kCriticalFlag)
                dr.fail("public Contract section must be critical");

            auto readSection = [&](SectionKind kind, auto&& fn) {
                auto it = entries.find(static_cast<indigo::u16>(kind));
                if (it == entries.end())
                    return;
                const auto& e = it->second;
                BinaryReader r(bytes.subspan(e.offset, e.size), e.offset);
                fn(r, e.count);
                if (!r.eof())
                    r.fail("section has trailing bytes");
                };
            readSection(SectionKind::kStrings,
                [&](BinaryReader& r, indigo::u32 c) { decodeStrings(r, c, result.module); });
            readSection(SectionKind::kTypes,
                [&](BinaryReader& r, indigo::u32 c) { decodeTypes(r, c, result.module); });
            readSection(SectionKind::kConstants,
                [&](BinaryReader& r, indigo::u32 c) { decodeConstants(r, c, result.module); });
            readSection(SectionKind::kGlobals,
                [&](BinaryReader& r, indigo::u32 c) { decodeGlobals(r, c, result.module); });
            readSection(SectionKind::kExterns,
                [&](BinaryReader& r, indigo::u32 c) { decodeExterns(r, c, result.module); });
            readSection(SectionKind::kFunctionDefs,
                [&](BinaryReader& r, indigo::u32 c) { decodeFunctionDefs(r, c, result.module); });
            readSection(SectionKind::kFunctionCode,
                [&](BinaryReader& r, indigo::u32 c) { decodeFunctionCode(r, c, result.module); });
            readSection(SectionKind::kDatabases,
                [&](BinaryReader& r, indigo::u32 c) { decodeDatabases(r, c, result.module); });
            readSection(SectionKind::kSchemas,
                [&](BinaryReader& r, indigo::u32 c) { decodeSchemas(r, c, result.module); });
            readSection(SectionKind::kTables,
                [&](BinaryReader& r, indigo::u32 c) { decodeTables(r, c, result.module); });
            readSection(SectionKind::kFields,
                [&](BinaryReader& r, indigo::u32 c) { decodeFields(r, c, result.module); });
            readSection(SectionKind::kDbPlans,
                [&](BinaryReader& r, indigo::u32 c) { decodeDbPlans(r, c, result.module); });
            readSection(SectionKind::kDebug,
                [&](BinaryReader& r, indigo::u32 c) { decodeDebug(r, c, result.module); });

            if (contract != entries.end()) {
                const auto& e = contract->second;
                // Schema version is two bytes; each entry has at least nine bytes.
                if (e.count == 0 || e.count > result.module.functions.size() || e.size < 2 ||
                    e.count >(e.size - 2) / 9)
                    throw DecodeFailure(e.offset, "invalid public Contract export count");
                readSection(SectionKind::kContract,
                    [&](BinaryReader& r, indigo::u32 c) { decodeContract(r, c, result.module, minor); });
            }

            for (const auto& issue : Validator{}.validate(result.module))
                result.errors.push_back({ 0, "IR validation failed after decode: " + issue.message });
            if (result.errors.empty() && minor != result.module.publicContractVersion())
                throw DecodeFailure(5, "INDI minor version does not match public signature types");
        }
        catch (const DecodeFailure& e) {
            result.errors.push_back({ e.m_offset, e.what() });
        }
        catch (const std::exception& e) {
            result.errors.push_back({ 0, e.what() });
        }
        return result;
    }

    std::vector<BinaryError> verify(std::span<const indigo::u8> bytes)
    {
        return deserialize(bytes).errors;
    }

} // namespace indigo
