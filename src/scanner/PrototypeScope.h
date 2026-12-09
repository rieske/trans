#ifndef PROTOTYPESCOPE_H_
#define PROTOTYPESCOPE_H_

#include "EnumConstantRegistry.h"
#include "IdentifierTable.h"
#include "ParseTypeTable.h"
#include "TagTable.h"

namespace scanner {

struct PrototypeScope {
    IdentifierTable::Scope names;
    ParseTypeTable::Scope types;
    EnumConstantRegistry::Scope enums;
    TagTable::Scope tags;
};

} // namespace scanner

#endif // PROTOTYPESCOPE_H_
