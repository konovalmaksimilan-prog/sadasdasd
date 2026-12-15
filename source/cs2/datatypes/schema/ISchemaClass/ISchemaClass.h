#pragma once

#include <cstddef>
#include <cstdint>

struct SchemaClassFieldData_t
{
    const char* szName = nullptr;
    void* pSchemaType = nullptr;
    std::uint32_t nSingleInheritanceOffset = 0;
    std::int32_t nMetadataSize = 0;
    void* pMetaData = nullptr;
};

struct SchemaClassInfoData_t
{
    void* pVtable = nullptr;
    const char* szName = nullptr;
    const char* szModuleName = nullptr;
    uint8_t pad_18[0x8]{};
    int m_nSize = 0;
    std::int16_t nFieldSize = 0;
    uint8_t pad_26[0x2]{};
    std::int16_t nStaticSize = 0;
    std::int16_t nMetadataSize = 0;
    std::uint8_t nAlignOf = 0;
    std::uint8_t nBaseClassesCount = 0;
    uint8_t pad_2E[0x2]{};
    SchemaClassFieldData_t* pFields = nullptr;
};

struct SchemaClassDeclaration
{
    void* vtable;
    const char* name;
    uint8_t pad_10[0x10];
    SchemaClassInfoData_t* classInfo;
};

struct SchemaClassEntry
{
    uint8_t pad_00[0x10];
    SchemaClassDeclaration* declaration;
};

class CSchemaSystemTypeScope
{
public:
    uint8_t pad_00[0x470];
    std::uint16_t classCount;
    uint8_t pad_472[0x6];
    SchemaClassEntry* classes;
};

class ISchemaSystem
{
public:
    CSchemaSystemTypeScope* FindTypeScopeForModule(const char* moduleName);
};
