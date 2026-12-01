#ifndef AMD64REGISTERS_H_
#define AMD64REGISTERS_H_

#include <utility>
#include <vector>

#include "Register.h"

namespace codegen {

class Value;

class Amd64Registers {
public:
    Register& getBasePointer();
    Register& getStackPointer();
    const std::vector<Register*>& getGeneralPurposeRegisters() const;
    const std::vector<Register*>& getCallerSavedRegisters() const;
    const std::vector<Register*>& getCalleeSavedRegisters() const;
    const std::vector<Register*>& getIntegerArgumentRegisters() const;
    Register& getRetrievalRegister();
    Register& getMultiplicationRegister();
    Register& getRemainderRegister();
    Register& getCounterRegister();
    // Caller-saved, non-arg register for indirect call targets (r10).
    Register& getIndirectCallTargetRegister();

    Value* valueIn(const Register& reg) const;
    Register* registerOf(const Value& value) const;
    void bind(Register& reg, Value& value);
    void unbind(const Register& reg);

private:
    Register rax { "rax" };
    Register rbx { "rbx" };
    Register rcx { "rcx" };
    Register rdx { "rdx" };
    Register rsi { "rsi" };
    Register rdi { "rdi" };

    Register r8 { "r8" };
    Register r9 { "r9" };
    Register r10 { "r10" };
    Register r11 { "r11" };
    Register r12 { "r12" };
    Register r13 { "r13" };
    Register r14 { "r14" };
    Register r15 { "r15" };

    Register stackPointer { "rsp" };
    Register basePointer { "rbp" };

    std::vector<Register*> generalPurposeRegisters { &rax, &rbx, &rcx, &rdx, &rdi, &rsi, &r8, &r9, &r10, &r11, &r12, &r13, &r14, &r15 };

    std::vector<Register*> callerSavedRegisters { &rcx, &rdx, &rsi, &rdi, &r8, &r9, &r10, &r11 };
    std::vector<Register*> calleeSavedRegisters { &rbx, &r12, &r13, &r14, &r15 };

    std::vector<Register*> integerArgumentRegisters { &rdi, &rsi, &rdx, &rcx, &r8, &r9 };

    std::vector<std::pair<Register*, Value*>> bindings;
};

} // namespace codegen

#endif // AMD64REGISTERS_H_
