/*
 * @Author: khfahqp khfahqp@gmail.com
 * @LastEditors: khfahqp khfahqp@gmail.com
 * Copyright (c) 2026 by khfahqp, All Rights Reserved.
 */

#pragma once

#include <indigo/Common.hpp>

#include <memory_resource>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace indigo {

  class StructSymbol;
  class TableSymbol;
  class EnumSymbol;

  enum class SemanticTypeKind : u8
  {
    kBool,
    kChar,

    kInt32,
    kInt64,
    kUInt32,
    kUInt64,

    kFloat32,
    kFloat64,
    kDecimal,

    kString,
    kBytes,

    kDate,
    kTime,
    kDateTime,

    kNullable,
    kArray,

    kStruct,
    kTable,
    kEnum,
    kRecord,

    kNull,
    kNoValue,
    kError,
  };

  class SemanticType
  {
  public:
    explicit SemanticType(SemanticTypeKind kind) : m_kind(kind)
    {
    }
    virtual ~SemanticType() = default;

    SemanticTypeKind kind() const noexcept
    {
      return m_kind;
    }

  private:
    SemanticTypeKind m_kind;
  };

  class PrimitiveType final : public SemanticType
  {
  public:
    explicit PrimitiveType(SemanticTypeKind kind) : SemanticType(kind)
    {
    }
  };

  class NullableType final : public SemanticType
  {
  public:
    explicit NullableType(SemanticType* inner) : SemanticType(SemanticTypeKind::kNullable), m_inner(inner)
    {
    }

    SemanticType* inner() const noexcept
    {
      return m_inner;
    }

  private:
    SemanticType* m_inner;
  };

  class ArrayType final : public SemanticType
  {
  public:
    explicit ArrayType(SemanticType* element) : SemanticType(SemanticTypeKind::kArray), m_element(element)
    {
    }

    SemanticType* element() const noexcept
    {
      return m_element;
    }

  private:
    SemanticType* m_element;
  };

  class StructType final : public SemanticType
  {
  public:
    explicit StructType(StructSymbol* symbol) : SemanticType(SemanticTypeKind::kStruct), m_symbol(symbol)
    {
    }

    StructSymbol* symbol() const noexcept
    {
      return m_symbol;
    }

  private:
    StructSymbol* m_symbol;
  };

  class TableType final : public SemanticType
  {
  public:
    explicit TableType(TableSymbol* symbol) : SemanticType(SemanticTypeKind::kTable), m_symbol(symbol)
    {
    }

    TableSymbol* symbol() const noexcept
    {
      return m_symbol;
    }

  private:
    TableSymbol* m_symbol;
  };

  class EnumType final : public SemanticType
  {
  public:
    explicit EnumType(EnumSymbol* symbol) : SemanticType(SemanticTypeKind::kEnum), m_symbol(symbol)
    {
    }

    EnumSymbol* symbol() const noexcept
    {
      return m_symbol;
    }

  private:
    EnumSymbol* m_symbol;
  };

  struct RecordFieldType
  {
    std::pmr::string name;
    SemanticType* type = nullptr;

    RecordFieldType(std::string_view name, SemanticType* type, std::pmr::memory_resource* mr)
      : name(name, mr), type(type)
    {
    }
  };

  class RecordType final : public SemanticType
  {
  public:
    explicit RecordType(std::pmr::memory_resource* mr) : SemanticType(SemanticTypeKind::kRecord), m_fields(mr)
    {
    }

    void addField(std::string_view name, SemanticType* type)
    {
      m_fields.emplace_back(name, type, m_fields.get_allocator().resource());
    }

    const std::pmr::vector<RecordFieldType>& fields() const noexcept
    {
      return m_fields;
    }

    SemanticType* fieldType(std::string_view name) const noexcept
    {
      for (const auto& field : m_fields) {
        if (std::string_view(field.name) == name) {
          return field.type;
        }
      }
      return nullptr;
    }

  private:
    std::pmr::vector<RecordFieldType> m_fields;
  };

  class NullType final : public SemanticType
  {
  public:
    NullType() : SemanticType(SemanticTypeKind::kNull)
    {
    }
  };

  class NoValueType final : public SemanticType
  {
  public:
    NoValueType() : SemanticType(SemanticTypeKind::kNoValue)
    {
    }
  };

  class ErrorType final : public SemanticType
  {
  public:
    ErrorType() : SemanticType(SemanticTypeKind::kError)
    {
    }
  };

  class TypeRegistry final
  {
  public:
    explicit TypeRegistry(std::pmr::memory_resource* mr);

    SemanticType* primitive(SemanticTypeKind kind) const noexcept;
    NullableType* nullable(SemanticType* inner);
    ArrayType* array(SemanticType* element);
    RecordType* record();

    NullType* nullType() noexcept
    {
      return &m_null;
    }
    NoValueType* noValueType() noexcept
    {
      return &m_noValue;
    }
    ErrorType* errorType() noexcept
    {
      return &m_error;
    }

    SemanticType* canonicalInt() const noexcept
    {
      return primitive(SemanticTypeKind::kInt32);
    }

    SemanticType* canonicalUInt() const noexcept
    {
      return primitive(SemanticTypeKind::kUInt32);
    }

  private:
    std::pmr::unordered_map<SemanticTypeKind, PrimitiveType*> m_primitives;
    std::pmr::unordered_map<SemanticType*, NullableType*> m_nullableTypes;
    std::pmr::unordered_map<SemanticType*, ArrayType*> m_arrayTypes;
    std::pmr::memory_resource* m_mr;

    NullType m_null;
    NoValueType m_noValue;
    ErrorType m_error;
  };

} // namespace indigo
