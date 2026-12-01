#include "StackMachine.h"

#include "Liveness.h"
#include "codegen/InternalError.h"

#include "SysVCallConv.h"
#include "types/ObjectAbi.h"

namespace {
const int MACHINE_WORD_SIZE = type::object_abi::MACHINE_WORD_SIZE;

} // namespace

namespace codegen {

StackMachine::StackMachine(std::ostream *ostream, InstructionSet& instructionSet,
        Amd64Registers& registers, const IrStringTable& strings) :
        assembly{ostream},
        instructionSet{&instructionSet},
        registers{&registers},
        strings_{strings} {}

const std::string& StackMachine::text(int id) const {
    static const std::string empty;
    if (id < 0) {
        return empty;
    }
    return strings_.get(id);
}

void StackMachine::put(std::deque<Value>& storage, std::vector<Value*>& byId, Value value) {
    const int id = value.id();
    if (id < 0) {
        internalError("StackMachine::put: Value has no intern id");
    }
    if (id >= static_cast<int>(byId.size())) {
        byId.resize(static_cast<std::size_t>(id) + 1, nullptr);
    }
    if (byId[static_cast<std::size_t>(id)] != nullptr) {
        internalError("StackMachine::put: duplicate intern id `" + strings_.get(id) + "`");
    }
    storage.push_back(std::move(value));
    byId[static_cast<std::size_t>(id)] = &storage.back();
}

void StackMachine::generatePreamble(const std::map<std::string, std::string>& constants,
        const std::vector<GlobalVariable>& globalVariables,
        const std::vector<std::string>& externalSymbols) {
    assembly.raw(instructionSet->preamble(constants, globalVariables, externalSymbols));
    for (const auto& global : globalVariables) {
        const int id = strings_.require(global.name);
        globalHomes.emplace(id, Address::globalLabel(global.name));
        // resolve() shell only; home is globalHomes, never register-cached.
        put(globalStorage, globalById, global.toValue(strings_));
    }
}

void StackMachine::finishInstruction() {
    for (auto& reg : registers->getGeneralPurposeRegisters()) {
        const Value* value = registers->valueIn(*reg);
        if (value && value->getLastUseOrdinal() >= 0 && value->getLastUseOrdinal() <= instructionOrdinal) {
            registers->unbind(*reg);
        }
    }
    ++instructionOrdinal;
}

void StackMachine::registerDefinedProcedure(int procedureName) {
    definedProcedures.insert(procedureName);
}

bool StackMachine::isDefinedProcedure(int name) const {
    return definedProcedures.count(name) > 0;
}

void StackMachine::startProcedure(const Procedure& procedure) {
    const std::string& procedureName = text(procedure.name);
    const std::vector<Value>& values = procedure.frame.locals;
    const std::vector<Value>& arguments = procedure.frame.arguments;
    const bool memoryReturn = procedure.memoryReturn;
    const bool variadic = procedure.variadic;

    emptyGeneralPurposeRegisters();
    frameHomes.clear();
    sretId_ = kNoSymbol;
    mainExitZero_ = text(procedure.name) == "main";
    variadicFrame.reset();
    const ProcedureLiveness live = computeProcedureLiveness(procedure);
    liveInAtLabel_ = live.atLabel;
    haveEdgeLiveness_ = true;
    liveAfterCall_ = live.afterCall;
    haveCallLiveness_ = true;
    addressTaken_ = live.addressTaken;
    hasFrame_ = true;
    frameLayout_ = {};
    instructionOrdinal = 0;
    const int lastNamedFormal = arguments.empty() ? kNoSymbol : arguments.back().id();
    if (procedure.exported) {
        assembly.raw(instructionSet->globl(procedureName) + "\n");
    }
    assembly.label(instructionSet->label(procedureName));
    assembly << instructionSet->push(registers->getBasePointer());
    assembly << instructionSet->mov(registers->getStackPointer(), registers->getBasePointer());

    auto wordSlots = [](const Value& v) {
        return type::object_abi::valueWords(v.getSizeInBytes());
    };
    // Highest exclusive word index among multi-word locals (index is a word offset).
    int nextLocalWord = 0;
    for (auto& value : values) {
        put(scopeStorage, scopeById, value);
        const int end = value.getIndex() + wordSlots(value);
        if (end > nextLocalWord) {
            nextLocalWord = end;
        }
    }
    SysVArgCounts argCounts;
    const auto& integerArgRegs = registers->getIntegerArgumentRegisters();
    const std::size_t maxIntegerRegs = integerArgRegs.size();
    struct IncomingRegArg {
        int name;
        SysVArgAssignment asgn;
    };
    std::vector<IncomingRegArg> incomingRegArgs;
    int localIndex{nextLocalWord};
    std::vector<const Value*> stackArgs;
    if (memoryReturn) {
        Value sret { procedure.sretId, localIndex, Type::INTEGRAL, MACHINE_WORD_SIZE };
        sretId_ = procedure.sretId;
        put(scopeStorage, scopeById, std::move(sret));
        registers->bind(*integerArgRegs[0], resolve(sretId_));
        argCounts.integerRegs = 1;
        localIndex += 1;
    }

    const int vaGpSlots = static_cast<int>(procedure.vaGpHomes.size());
    const int vaXmmWordsEach = SYSV_XMM_SAVE_STRIDE / MACHINE_WORD_SIZE;
    const int vaSaveBaseIndex = variadic ? localIndex : -1;
    if (variadic) {
        localIndex += vaGpSlots + static_cast<int>(procedure.vaXmmHomes.size()) * vaXmmWordsEach;
    }

    for (auto& argument : arguments) {
        const SysVArgAssignment asgn = assignSysVArg(argument.getClassification(), argCounts, maxIntegerRegs);
        if (asgn.onStack) {
            stackArgs.push_back(&argument);
            continue;
        }
        const int home = type::object_abi::takeAlignedWords(
                localIndex, argument.getClassification().alignBytes, wordSlots(argument));
        Value registerArgument = argument.withIndex(home);
        const int argumentId = registerArgument.id();
        put(scopeStorage, scopeById, std::move(registerArgument));
        if (asgn.count == 1 && asgn.slots[0] == SysVArgSlot::IntegerReg
                && argument.getClassification().gprExtend == type::sysv::GprExtend::None
                && !memoryOnly(argument)) {
            registers->bind(*integerArgRegs[asgn.indices[0]], resolve(argumentId));
        } else {
            incomingRegArgs.push_back({ argumentId, asgn });
        }
    }

    std::vector<SysVStackArg> stackSpecs;
    stackSpecs.reserve(stackArgs.size());
    for (const Value* argument : stackArgs) {
        stackSpecs.push_back({ argument->getSizeInBytes(), argument->getClassification().alignBytes });
    }
    const SysVStackLayout stackLayout = layoutSysVStackArgs(stackSpecs);
    for (std::size_t i = 0; i < stackArgs.size(); ++i) {
        const Value& argument = *stackArgs[i];
        put(scopeStorage, scopeById, argument);
        registerFrameHome(argument.id(), Address::frame(FrameBase::BasePointer,
                2 * MACHINE_WORD_SIZE + stackLayout.slots[i].offsetBytes));
    }

    if (variadic) {
        createVaSaveHomes(vaSaveBaseIndex, procedure.vaGpHomes, procedure.vaXmmHomes);
    }

    int savedRegistersStack = useCalleeSaved_
            ? static_cast<int>(registers->getCalleeSavedRegisters().size()) * MACHINE_WORD_SIZE
            : 0;
    frameLayout_ = type::object_abi::frameLayout(localIndex, savedRegistersStack);
    int returns = 0;
    for (const Instruction& instruction : procedure.body) {
        if (instruction.op == Op::Return || instruction.op == Op::VoidReturn) {
            ++returns;
        }
    }
    calleeSavedRegisters.clear();
    shareEpilogue_ = !useCalleeSaved_ && returns > 1;
    if (shareEpilogue_) {
        epilogueLabel_ = "__epi" + std::to_string(++wideLabel_);
    }
    assembly << instructionSet->sub(registers->getStackPointer(), frameLayout_.subBytes);
    if (useCalleeSaved_) {
        pushCalleeSavedRegisters();
    }
    for (auto& value : scopeStorage) {
        if (frameHomes.count(value.id())) {
            continue;
        }
        registerFrameHome(value.id(), spillSlotAddress(value));
    }

    // sret is not an IR value, so edge spills will not keep rdi. Home it before the body.
    if (memoryReturn) {
        storeRegisterValue(*integerArgRegs[0]);
    }

    for (const auto& incoming : incomingRegArgs) {
        Value& home = resolve(incoming.name);
        for (int i = 0; i < incoming.asgn.count; ++i) {
            if (incoming.asgn.slots[static_cast<std::size_t>(i)] == SysVArgSlot::IntegerReg) {
                storeWord(*integerArgRegs[incoming.asgn.indices[static_cast<std::size_t>(i)]], home, i);
            } else {
                storeEightbyteFromXmm(static_cast<int>(incoming.asgn.indices[static_cast<std::size_t>(i)]),
                        home, i, {});
            }
        }
    }

    if (variadic) {
        dumpVariadicSaveArea(procedure.vaGpHomes, procedure.vaXmmHomes);
        spillGeneralPurposeRegisters();
        emptyGeneralPurposeRegisters();
        variadicFrame = VariadicFrame {
                addressOf(resolve(procedure.vaGpHomes[0])),
                Address::frame(FrameBase::BasePointer, 2 * MACHINE_WORD_SIZE),
                lastNamedFormal,
                stackLayout.endOffset,
                sysvNamedGpOffset(argCounts),
                sysvNamedFpOffset(argCounts),
        };
    }

    for (const auto& incoming : incomingRegArgs) {
        bindGprExtended(resolve(incoming.name));
    }
}

void StackMachine::setOptLevel(int optLevel) {
    useCalleeSaved_ = optLevel > 0;
}

void StackMachine::endProcedure() {
    if (shareEpilogue_) {
        emitEpilogue();
    }
    emptyGeneralPurposeRegisters();
    scopeStorage.clear();
    scopeById.clear();
    frameHomes.clear();
    calleeSavedRegisters.clear();
    shareEpilogue_ = false;
    epilogueLabel_.clear();
    sretId_ = kNoSymbol;
    variadicFrame.reset();
    haveEdgeLiveness_ = false;
    haveCallLiveness_ = false;
    liveInAtLabel_.clear();
    liveAfterCall_.clear();
    addressTaken_.clear();
    hasFrame_ = false;
    frameLayout_ = {};
}

void StackMachine::label(int name) {
    spillAcrossEdge(name);
    emptyGeneralPurposeRegisters();
    assembly.label(instructionSet->label(text(name)));
}

void StackMachine::jump(JumpCondition jumpCondition, int label, bool signedRel) {
    // Taken edges skip the stores label() emits in front of the join.
    spillAcrossEdge(label);
    const std::string& labelName = text(label);
    const bool unordered = unorderedCompare_;
    unorderedCompare_ = false;
    // ucomi sets ZF and CF for NaN. ja/jae already exclude that. The others do not.
    if (unordered && (jumpCondition == JumpCondition::IF_EQUAL
                    || jumpCondition == JumpCondition::IF_BELOW
                    || jumpCondition == JumpCondition::IF_BELOW_OR_EQUAL)) {
        const std::string skip = "__uo" + std::to_string(++wideLabel_);
        assembly << instructionSet->jp(skip);
        switch (jumpCondition) {
        case JumpCondition::IF_EQUAL:
            assembly << instructionSet->je(labelName);
            break;
        case JumpCondition::IF_BELOW:
            assembly << instructionSet->jb(labelName);
            break;
        default:
            assembly << instructionSet->jbe(labelName);
            break;
        }
        assembly.label(instructionSet->label(skip));
        return;
    }
    if (unordered && jumpCondition == JumpCondition::IF_NOT_EQUAL) {
        assembly << instructionSet->jp(labelName);
        assembly << instructionSet->jne(labelName);
        return;
    }
    switch (jumpCondition) {
    case JumpCondition::IF_EQUAL:
        assembly << instructionSet->je(labelName);
        break;
    case JumpCondition::IF_NOT_EQUAL:
        assembly << instructionSet->jne(labelName);
        break;
    case JumpCondition::IF_ABOVE:
        assembly << (signedRel ? instructionSet->jg(labelName) : instructionSet->ja(labelName));
        break;
    case JumpCondition::IF_BELOW:
        assembly << (signedRel ? instructionSet->jl(labelName) : instructionSet->jb(labelName));
        break;
    case JumpCondition::IF_ABOVE_OR_EQUAL:
        assembly << (signedRel ? instructionSet->jge(labelName) : instructionSet->jae(labelName));
        break;
    case JumpCondition::IF_BELOW_OR_EQUAL:
        assembly << (signedRel ? instructionSet->jle(labelName) : instructionSet->jbe(labelName));
        break;
    case JumpCondition::UNCONDITIONAL:
    default:
        assembly << instructionSet->jmp(labelName);
    }
}

void StackMachine::spillGeneralPurposeRegisters() {
    for (auto& reg : registers->getGeneralPurposeRegisters()) {
        storeRegisterValue(*reg);
    }
}

void StackMachine::spillAcrossEdge(int label) {
    if (!haveEdgeLiveness_) {
        spillGeneralPurposeRegisters();
        return;
    }
    const auto it = liveInAtLabel_.find(label);
    if (it == liveInAtLabel_.end()) {
        spillGeneralPurposeRegisters();
        return;
    }
    for (auto& reg : registers->getGeneralPurposeRegisters()) {
        const Value* value = registers->valueIn(*reg);
        if (value && it->second.count(value->id()) != 0) {
            storeRegisterValue(*reg);
        }
    }
}

bool StackMachine::mayAliasStore(int id) const {
    return addressTaken_.count(id) != 0 || globalHomes.count(id) != 0;
}

void StackMachine::spillAliasedRegisters(int exceptId) {
    for (auto& reg : registers->getGeneralPurposeRegisters()) {
        const Value* value = registers->valueIn(*reg);
        if (value && value->id() != exceptId && mayAliasStore(value->id())) {
            storeRegisterValue(*reg);
        }
    }
}

void StackMachine::spillCallerSavedRegisters() {
    const auto liveIt = haveCallLiveness_ ? liveAfterCall_.find(instructionOrdinal) : liveAfterCall_.end();
    const bool filtered = liveIt != liveAfterCall_.end();
    const std::unordered_set<int>* live = filtered ? &liveIt->second : nullptr;
    for (auto& reg : registers->getCallerSavedRegisters()) {
        const Value* held = registers->valueIn(*reg);
        if (held && (!live || live->count(held->id()) != 0 || !held->isExpressionTemp())) {
            storeRegisterValue(*reg);
        }
    }
}

void StackMachine::dropCallerSavedBindings() {
    for (auto& reg : registers->getCallerSavedRegisters()) {
        registers->unbind(*reg);
    }
}

type::sysv::GprForm StackMachine::emitLoad(Value& symbol, Register& dest) {
    if (symbol.getType() == Type::INTEGRAL) {
        return loadPromoted(symbol, dest);
    }
    return emit(isSseFloat32(symbol) ? instructionSet->movDword(homeOperand(symbol, 0), dest)
                                     : instructionSet->mov(homeOperand(symbol, 0), dest));
}

void StackMachine::emitStore(Register& source, Value& symbol) {
    if (isSseFloat32(symbol)) {
        assembly << instructionSet->movDword(source, homeOperand(symbol, 0));
        return;
    }
    storeObject(source, homeOperand(symbol, 0), symbol.getSizeInBytes());
}

// Bind a freshly computed result to its destination symbol. Memory-only values (globals, volatile):
// commit to memory; never attach a register to such a Value (loads use scratch only).
// Locals/temps use register residence and lazy write-back.
void StackMachine::bindResult(Register& reg, Value& result, type::sysv::GprForm held) {
    if (memoryOnly(result)) {
        emitStore(reg, result);
        return;
    }
    if (!type::sysv::alreadyExtended(held, gprForm(result))) {
        const type::sysv::GprExtend ext = result.getClassification().gprExtend;
        if (ext == type::sysv::GprExtend::Sign) {
            assembly << instructionSet->signExtend(reg, result.getSizeInBytes());
        } else if (ext == type::sysv::GprExtend::Zero) {
            assembly << instructionSet->zeroExtend(reg, result.getSizeInBytes());
        }
    }
    registers->bind(reg, result);
}

type::sysv::GprForm StackMachine::emit(const Emitted& instruction) {
    assembly << instruction;
    return instruction.form;
}

void StackMachine::emitResult(Register& reg, Value& result, const Emitted& instruction) {
    bindResult(reg, result, emit(instruction));
}

void StackMachine::storeRegisterValue(Register& reg) {
    if (Value* value = registers->valueIn(reg)) {
        registers->unbind(reg);
        emitStore(reg, *value);
    }
}

void StackMachine::emptyGeneralPurposeRegisters() {
    for (auto& reg : registers->getGeneralPurposeRegisters()) {
        registers->unbind(*reg);
    }
}

void StackMachine::pushCalleeSavedRegisters() {
    pushRegisters(registers->getCalleeSavedRegisters(), calleeSavedRegisters);
}

void StackMachine::popCalleeSavedRegisters() {
    if (!calleeSavedRegisters.empty()) {
        const int offset = -frameLayout_.subBytes
                - static_cast<int>(calleeSavedRegisters.size()) * MACHINE_WORD_SIZE;
        assembly << instructionSet->lea(
                MemoryOperand::at(registers->getBasePointer(), offset), registers->getStackPointer());
    }
    popRegisters(calleeSavedRegisters);
}

void StackMachine::pushRegisters(std::vector<Register*> source, std::vector<Register*>& destination) {
    for (auto& reg : source) {
        pushRegister(*reg, destination);
    }
}

void StackMachine::popRegisters(std::vector<Register*> registers) {
    for (auto& reg : registers) {
        assembly << instructionSet->pop(*reg);
    }
}

void StackMachine::pushRegister(Register& reg, std::vector<Register*>& registers) {
    registers.insert(registers.begin(), &reg);
    assembly << instructionSet->push(reg);
}

void StackMachine::emitEpilogue() {
    assembly.label(instructionSet->label(epilogueLabel_));
    assembly << instructionSet->leave();
    assembly << instructionSet->ret();
}

bool StackMachine::isCalleeSaved(const Register& reg) const {
    for (Register* saved : registers->getCalleeSavedRegisters()) {
        if (saved == &reg) {
            return true;
        }
    }
    return false;
}

void StackMachine::emitReturn() {
    if (useCalleeSaved_) {
        popCalleeSavedRegisters();
        assembly << instructionSet->leave();
        assembly << instructionSet->ret();
        return;
    }
    if (shareEpilogue_) {
        assembly << instructionSet->jmp(epilogueLabel_);
        return;
    }
    assembly << instructionSet->leave();
    assembly << instructionSet->ret();
}

void StackMachine::storeInMemory(Value& symbol) {
    if (Register* reg = registers->registerOf(symbol)) {
        storeRegisterValue(*reg);
    }
}

Address StackMachine::spillSlotAddress(const Value& symbol) const {
    if (hasFrame_) {
        return Address::frame(FrameBase::BasePointer,
                -frameLayout_.homeBytes + symbol.getIndex() * MACHINE_WORD_SIZE);
    }
    int offset = symbol.getIndex() * MACHINE_WORD_SIZE;
    return Address::frame(FrameBase::StackPointer, offset);
}

void StackMachine::registerFrameHome(int id, Address address) {
    if (!frameHomes.emplace(id, std::move(address)).second) {
        internalError("duplicate frame home registration");
    }
}

bool StackMachine::residesInMemory(const Value& symbol) const {
    return memoryOnly(symbol) || !registers->registerOf(symbol);
}

bool StackMachine::memoryOnly(const Value& symbol) const {
    return addressOf(symbol).isGlobal() || (symbol.isVolatile() && !symbol.isExpressionTemp());
}

Address StackMachine::addressOf(const Value& symbol) const {
    const int id = symbol.id();
    auto frame = frameHomes.find(id);
    if (frame != frameHomes.end()) {
        return frame->second;
    }
    auto global = globalHomes.find(id);
    if (global != globalHomes.end()) {
        return global->second;
    }
    // No registered home: a temporary. Its spill slot is derived from Value::index, which the
    // code generator must keep consistent with the value's position among the frame's locals.
    return spillSlotAddress(symbol);
}

MemoryOperand StackMachine::memoryOperand(const Address& address, int byteOffset) const {
    if (address.isGlobal()) {
        return MemoryOperand::global(address.label(), byteOffset);
    }
    const Register& base = address.frameBase() == FrameBase::BasePointer ?
            registers->getBasePointer() : registers->getStackPointer();
    return MemoryOperand::at(base, address.offsetBytes() + byteOffset);
}

MemoryOperand StackMachine::memoryOperand(Value& symbol, int byteOffset) {
    storeInMemory(symbol);
    return memoryOperand(addressOf(symbol), byteOffset);
}

Register& StackMachine::cachedRegister(const Value& symbol) const {
    Register* reg = registers->registerOf(symbol);
    require(reg, "register caching the value");
    return *reg;
}

bool StackMachine::allocatable(const Register& reg) const {
    return useCalleeSaved_ || !isCalleeSaved(reg);
}

Register& StackMachine::get64BitRegister() {
    for (auto& reg : registers->getGeneralPurposeRegisters()) {
        if (allocatable(*reg) && !registers->valueIn(*reg)) {
            return *reg;
        }
    }
    for (auto& reg : registers->getGeneralPurposeRegisters()) {
        if (allocatable(*reg)) {
            storeRegisterValue(*reg);
            return *reg;
        }
    }
    internalError("unable to get a free register");
}

Register& StackMachine::get64BitRegisterExcluding(Register& registerToExclude) {
    return get64BitRegisterExcluding(std::vector<Register*> { &registerToExclude });
}

Register& StackMachine::get64BitRegisterExcluding(const std::vector<Register*>& exclude) {
    auto excluded = [&](Register* reg) {
        for (Register* skip : exclude) {
            if (reg == skip) {
                return true;
            }
        }
        return false;
    };
    for (auto& reg : registers->getGeneralPurposeRegisters()) {
        if (!excluded(reg) && allocatable(*reg) && !registers->valueIn(*reg)) {
            return *reg;
        }
    }
    for (auto& reg : registers->getGeneralPurposeRegisters()) {
        if (!excluded(reg) && allocatable(*reg)) {
            storeRegisterValue(*reg);
            return *reg;
        }
    }
    internalError("unable to get a free register");
}

Register& StackMachine::getCounterRegister() {
    Register& counter = registers->getCounterRegister();
    storeRegisterValue(counter);
    return counter;
}

Register& StackMachine::assignRegisterTo(Value& symbol) {
    Register& reg = get64BitRegister();
    const type::sysv::GprForm form = emitLoad(symbol, reg);
    // Memory-only values stay unbound (scratch in reg).
    if (!memoryOnly(symbol)) {
        bindResult(reg, symbol, form);
    }
    return reg;
}

Register& StackMachine::assignRegisterExcluding(Value& symbol, Register& registerToExclude) {
    Register& reg = get64BitRegisterExcluding(registerToExclude);
    const type::sysv::GprForm form = emitLoad(symbol, reg);
    if (!memoryOnly(symbol)) {
        bindResult(reg, symbol, form);
    }
    return reg;
}

void StackMachine::setScope(std::vector<Value> variables) {
    for (auto& var : variables) {
        put(scopeStorage, scopeById, var);
        registerFrameHome(scopeStorage.back().id(), spillSlotAddress(scopeStorage.back()));
    }
}

Value& StackMachine::resolve(int id) {
    if (id >= 0 && id < static_cast<int>(scopeById.size()) && scopeById[static_cast<std::size_t>(id)] != nullptr) {
        return *scopeById[static_cast<std::size_t>(id)];
    }
    if (id >= 0 && id < static_cast<int>(globalById.size()) && globalById[static_cast<std::size_t>(id)] != nullptr) {
        return *globalById[static_cast<std::size_t>(id)];
    }
    internalError("no storage for symbol `" + text(id)
            + "` (function designator or missing global?)");
}

} // namespace codegen

