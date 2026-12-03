#include "ValueScope.h"

#include <algorithm>
#include <stdexcept>

#include "translation_unit/Context.h"
#include "types/ObjectAbi.h"

const std::string TEMP_PREFIX = "$t";

namespace {

unsigned nextTemp { 0 };

std::string generateTempName() {
    return TEMP_PREFIX + std::to_string(++nextTemp);
}

} // namespace

namespace semantic_analyzer {

int ValueScope::wordSlotsFor(const type::Type& type) {
    return type::object_abi::valueWords(type.getSize());
}

int ValueScope::allocateAutomatic(const type::Type& type) {
    return type::object_abi::takeAlignedWords(
            nextLocalWordIndex, type.getAlignment(), wordSlotsFor(type));
}

bool ValueScope::insertEnumerator(SymbolKey key, type::IntegerConstant value) {
    if (localSymbols.find(key) != localSymbols.end()) {
        return false;
    }
    symbols::ValueEntry entry {
            key.source, value.type, translation_unit::Context { "", 0 }, 0,
            symbols::Storage::Automatic, key.source };
    entry.markEnumerator(std::move(value));
    localSymbols.insert(std::make_pair(std::move(key), std::move(entry)));
    return true;
}

bool ValueScope::insertSymbol(SymbolKey key, const type::Type& type, translation_unit::Context context,
        symbols::Storage storage, std::string objectName, std::string sourceName) {
    if (localSymbols.find(key) != localSymbols.end()) {
        return false;
    }
    int index = 0;
    if (storage == symbols::Storage::Automatic) {
        index = allocateAutomatic(type);
    }
    symbols::ValueEntry entry {
            std::move(objectName), type, context, index, storage, std::move(sourceName) };
    localSymbols.insert(std::make_pair(std::move(key), std::move(entry)));
    return true;
}

void ValueScope::insertFunctionArgument(std::string objectName, const type::Type& type,
        translation_unit::Context context, std::string sourceName) {
    auto existingArgument = std::find_if(arguments.begin(), arguments.end(),
            [&sourceName](const symbols::ValueEntry& entry) {
                return entry.sourceName() == sourceName;
            });
    if (existingArgument == arguments.end()) {
        symbols::ValueEntry entry {
                std::move(objectName), type, context, static_cast<int>(arguments.size()),
                symbols::Storage::Automatic, std::move(sourceName) };
        arguments.push_back(std::move(entry));
    }
}

const symbols::ValueEntry* ValueScope::find(const SymbolKey& key) const {
    auto it = localSymbols.find(key);
    if (it == localSymbols.end()) {
        return nullptr;
    }
    return &it->second;
}

const symbols::ValueEntry& ValueScope::lookup(const SymbolKey& key) const {
    if (const symbols::ValueEntry* entry = find(key)) {
        return *entry;
    }
    throw std::logic_error {
            "internal compiler error: no symbol named `" + key.source + "`" };
}

const symbols::ValueEntry* ValueScope::findArgumentBySource(const std::string& source) const {
    auto it = std::find_if(arguments.begin(), arguments.end(),
            [&source](const symbols::ValueEntry& entry) {
                return entry.sourceName() == source;
            });
    if (it == arguments.end()) {
        return nullptr;
    }
    return &*it;
}

void ValueScope::setStaticInit(const SymbolKey& key, std::vector<symbols::StaticInitValue> words) {
    localSymbols.at(key).setStaticInit(std::move(words));
}

void ValueScope::promoteExternToDefinition(const SymbolKey& key) {
    localSymbols.at(key).promoteExternToDefinition();
}

void ValueScope::markDefiningInitializer(const SymbolKey& key) {
    localSymbols.at(key).markDefiningInitializer();
}

void ValueScope::refineType(const SymbolKey& key, const type::Type& type) {
    localSymbols.at(key).refineType(type);
}

void ValueScope::setContext(const SymbolKey& key, translation_unit::Context context) {
    localSymbols.at(key).setContext(std::move(context));
}

void ValueScope::markFunctionDefined(const SymbolKey& key) {
    localSymbols.at(key).markFunctionDefined();
}

void ValueScope::applyFunctionSpecifiers(const SymbolKey& key, bool isInline, bool isNoreturn, bool isExtern) {
    localSymbols.at(key).applyFunctionSpecs(isInline, isNoreturn, isExtern);
}

// A temporary holds a value, and values are unqualified (C 6.3.2.1p2).
const symbols::ValueEntry& ValueScope::createTemporarySymbol(const type::Type& type) {
    return createUnnamedLocalObject(type.withoutTopLevelQualifiers());
}

const symbols::ValueEntry& ValueScope::createUnnamedLocalObject(const type::Type& type) {
    std::string tempName = generateTempName();
    const int index = allocateAutomatic(type);
    symbols::ValueEntry temp { std::move(tempName), type, translation_unit::Context { "", 0 }, index };
    if (!type.isVolatile()) {
        temp.markExpressionTemp();
    }
    const auto inserted = localSymbols.insert(
            std::make_pair(SymbolKey { 0, temp.getName() }, std::move(temp)));
    return inserted.first->second;
}

const std::map<SymbolKey, symbols::ValueEntry>& ValueScope::getSymbols() const {
    return localSymbols;
}

std::vector<symbols::ValueEntry> ValueScope::getArguments() const {
    return arguments;
}

} // namespace semantic_analyzer

