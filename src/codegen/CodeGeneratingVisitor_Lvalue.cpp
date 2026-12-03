#include "CodeGeneratingVisitor.h"
#include "ast/AstNodes.h"

#include "codegen/IrBuilders.h"
#include "symbols/AddressPlan.h"

namespace codegen {

void CodeGeneratingVisitor::emitStore(ast::Expression& target, int value) {
    if (const auto* object = store_.object(&target)) {
        emitAssignUnlessSame(value, id(*object), true);
        return;
    }
    auto* lvalue = target.getLvalueSymbol(store_);
    if (!lvalue) {
        emitAssignUnlessSame(value, id(*target.getResultSymbol(store_)));
        return;
    }
    if (const auto* bits = symbols::bitFieldOf(store_.addressPlan(&target))) {
        emitBitFieldInsert(id(*lvalue), value, *bits, target.expressionType());
        // Assignment yields the stored field after promotion, not the untruncated RHS.
        emitBitFieldExtract(value, value, { bits->width, 0, bits->isSigned });
        return;
    }
    emit(ir::lvalueAssign(value, id(*lvalue), target.expressionType().isVolatile()));
}

} // namespace codegen
