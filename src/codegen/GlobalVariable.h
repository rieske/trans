#ifndef GLOBALVARIABLE_H_
#define GLOBALVARIABLE_H_

#include <string>
#include <vector>

#include "IrStringTable.h"
#include "Value.h"
#include "symbols/StaticInit.h"
#include "types/ObjectAbi.h"

namespace codegen {

enum class ObjectEmission {
    DefineExternal,
    DefineInternal,
    Reference
};

// .data object.
struct GlobalVariable {
    std::string name;
    int sizeInBytes;
    int alignBytes { 1 };
    Type valueType { Type::INTEGRAL };
    type::sysv::Classification classification {};
    std::vector<symbols::StaticInitValue> initValues;
    ObjectEmission emission { ObjectEmission::DefineExternal };
    bool isVolatile { false };

    Value toValue(const IrStringTable& strings) const {
        Value value { strings.require(name), 0, valueType, sizeInBytes, classification };
        if (isVolatile) {
            value.markVolatile();
        }
        return value;
    }

    bool emitAsDword() const {
        return valueType == Type::FLOATING && sizeInBytes == 4;
    }

    std::vector<symbols::StaticInitValue> initValuesOrZeros() const {
        if (!initValues.empty()) {
            return initValues;
        }
        const int words = type::object_abi::dataWords(sizeInBytes);
        return std::vector<symbols::StaticInitValue>(
                static_cast<std::size_t>(words > 0 ? words : 1), symbols::StaticWord {});
    }
};

} // namespace codegen

#endif // GLOBALVARIABLE_H_
