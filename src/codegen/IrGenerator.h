#ifndef CODEGEN_IR_GENERATOR_H_
#define CODEGEN_IR_GENERATOR_H_

#include "Instruction.h"
#include "ast/AbstractSyntaxTree.h"

#include <vector>

namespace codegen {

IntermediateRepresentation generateIr(ast::AbstractSyntaxTree& tree, int optLevel,
        const std::vector<symbols::ValueEntry>& dataHomes);

} // namespace codegen

#endif // CODEGEN_IR_GENERATOR_H_
