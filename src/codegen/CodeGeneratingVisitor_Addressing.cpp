#include "CodeGeneratingVisitor.h"
#include "codegen/InternalError.h"
#include "ast/AstNodes.h"
#include "codegen/IrBuilders.h"

#include <string>

#include "types/TypeQuery.h"

#include "ast/VlaExpressionTable.h"
#include "symbols/ValueEntry.h"

namespace codegen {

void CodeGeneratingVisitor::emitArrayObjectAddress(const symbols::ValueEntry& object,
        int dest) {
    if (type::hasRuntimeSize(object.getType())) {
        emit(ir::assign(id(object), dest));
        return;
    }
    emit(ir::addressOf(id(object), dest));
}

void CodeGeneratingVisitor::emitSizeofProduct(const type::Type& measured, int result) {
    if (!type::hasComputableRuntimeSize(measured)) {
        return;
    }
    bool haveProduct = false;
    auto mulFactor = [&](int factor) {
        if (!haveProduct) {
            emit(ir::assign(factor, result));
            haveProduct = true;
            return;
        }
        emit(ir::mul(result, factor, result));
    };
    auto emitConst = [&](int n) {
        const int scratch = addScratchValue(type::signedInteger());
        emit(ir::assignConstant(id(std::to_string(n)), scratch));
        mulFactor(scratch);
    };
    type::Type t = measured;
    while (t.isArray()) {
        if (t.isVariableArray()) {
            const auto captured = vlaBounds_.find(t.vlaBound().get());
            if (captured == vlaBounds_.end()) {
                internalError("VLA bound used before it was evaluated");
            }
            mulFactor(captured->second);
        } else if (!t.isIncompleteArray()) {
            emitConst(t.getArraySize());
        }
        t = t.getElementType();
    }
    if (!type::hasRuntimeSize(t)) {
        emitConst(t.getSize());
    }
}

void CodeGeneratingVisitor::captureVlaBounds(const type::Type& declared) {
    if (declared.isArray()) {
        if (auto bound = declared.vlaBound(); bound && !bound->unspecified && !vlaBounds_.contains(bound.get())) {
            auto expression = vlas_->require(bound.get());
            expression->accept(*this);
            const int captured = addFrameTemp(module_.strings, *currentProcedure_,
                    expression->valueType(store_), false);
            emit(ir::assign(convertedResult(*expression), captured));
            vlaBounds_.emplace(bound.get(), captured);
        }
        captureVlaBounds(declared.getElementType());
    } else if (declared.isPointer()) {
        captureVlaBounds(declared.dereference());
    } else if (declared.isFunction()) {
        captureVlaBounds(declared.getFunction().getReturnType());
    }
}

CodeGeneratingVisitor::ScaledIndex CodeGeneratingVisitor::scaleIndex(const type::Type& objectType,
        int indexName, int constantStrideBytes) {
    if (!type::hasComputableRuntimeSize(objectType)) {
        return {indexName, constantStrideBytes};
    }
    const int bytes = addScratchValue(type::signedInteger());
    emitSizeofProduct(objectType, bytes);
    emit(ir::mul(indexName, bytes, bytes));
    return {bytes, 1};
}

} // namespace codegen
