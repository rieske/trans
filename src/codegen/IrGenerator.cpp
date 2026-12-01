#include "IrGenerator.h"

#include "CodeGeneratingVisitor.h"
#include "FrameLayout.h"
#include "IrPasses.h"
#include "ValueKind.h"
#include "symbols/ValueEntry.h"
#include "types/SysVClassify.h"

namespace codegen {

namespace {

GlobalVariable toGlobalVariable(const symbols::ValueEntry& symbol) {
    GlobalVariable gv;
    gv.name = symbol.getName();
    gv.sizeInBytes = symbol.getType().getSize();
    gv.alignBytes = symbol.getType().getAlignment();
    gv.valueType = valueKindFromCType(symbol.getType());
    gv.classification = type::sysv::classify(symbol.getType());
    gv.isVolatile = symbol.getType().isVolatile();
    gv.initValues = symbol.staticInit();
    gv.emission = symbol.isExtern() ? ObjectEmission::Reference
            : symbol.isStatic() ? ObjectEmission::DefineInternal : ObjectEmission::DefineExternal;
    return gv;
}

} // namespace

IntermediateRepresentation generateIr(ast::AbstractSyntaxTree& tree, int optLevel,
        const std::vector<symbols::ValueEntry>& dataHomes) {
    CodeGeneratingVisitor visitor(tree.annotations(), tree.vlaExpressions());
    tree.accept(visitor);
    IntermediateRepresentation ir = visitor.takeIr();
    for (const auto& symbol : dataHomes) {
        ir.globals.push_back(toGlobalVariable(symbol));
    }
    ir = runIrPasses(std::move(ir), optLevel);
    for (auto& procedure : ir.procedures) {
        procedure.frame.locals = packFrameValues(std::move(procedure.frame.locals), procedure.body);
    }
    return ir;
}

} // namespace codegen
