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
        const type::Type unit = target.expressionType();
        emitBitFieldInsert(id(*lvalue), value, *bits, unit);
        // Assignment yields the stored field after promotion, not the untruncated RHS.
        const int container = addScratchValue(unit);
        emit(ir::dereference(id(*lvalue), container, unit.isVolatile()));
        emitBitFieldExtract(container, value, *bits);
        return;
    }
    emit(ir::lvalueAssign(value, id(*lvalue), target.expressionType().isVolatile()));
}

} // namespace codegen
