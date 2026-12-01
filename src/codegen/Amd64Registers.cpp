#include "Amd64Registers.h"

#include "Value.h"
#include "codegen/InternalError.h"
#include "types/ObjectAbi.h"

#include <algorithm>

namespace codegen {

Register& codegen::Amd64Registers::getBasePointer() {
    return basePointer;
}

Register& Amd64Registers::getStackPointer() {
    return stackPointer;
}

const std::vector<Register*>& Amd64Registers::getGeneralPurposeRegisters() const {
    return generalPurposeRegisters;
}

const std::vector<Register*>& Amd64Registers::getCallerSavedRegisters() const {
    return callerSavedRegisters;
}

const std::vector<Register*>& Amd64Registers::getCalleeSavedRegisters() const {
    return calleeSavedRegisters;
}

const std::vector<Register*>& Amd64Registers::getIntegerArgumentRegisters() const {
    return integerArgumentRegisters;
}

Register& Amd64Registers::getRetrievalRegister() {
    return rax;
}

Register& Amd64Registers::getMultiplicationRegister() {
    return rax;
}

Register& Amd64Registers::getRemainderRegister() {
    return rdx;
}

Register& Amd64Registers::getCounterRegister() {
    return rcx;
}

Register& Amd64Registers::getIndirectCallTargetRegister() {
    return r10;
}

Value* Amd64Registers::valueIn(const Register& reg) const {
    const auto binding = std::ranges::find(bindings, &reg, &std::pair<Register*, Value*>::first);
    return binding == bindings.end() ? nullptr : binding->second;
}

Register* Amd64Registers::registerOf(const Value& value) const {
    const auto binding = std::ranges::find(bindings, value.id(), [](const auto& b) { return b.second->id(); });
    return binding == bindings.end() ? nullptr : binding->first;
}

void Amd64Registers::bind(Register& reg, Value& value) {
    if (type::object_abi::valueWords(value.getSizeInBytes()) != 1) {
        internalError("a register caches a single-word value");
    }
    std::erase_if(bindings, [&](const auto& b) { return b.second->id() == value.id(); });
    if (valueIn(reg)) {
        internalError(reg.getName() + " already caches another value");
    }
    bindings.emplace_back(&reg, &value);
}

void Amd64Registers::unbind(const Register& reg) {
    std::erase_if(bindings, [&](const auto& b) { return b.first == &reg; });
}

} // namespace codegen
