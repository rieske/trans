#include "SemanticAnalysisVisitorInternal.h"

namespace semantic_analyzer {

void SemanticAnalysisVisitor::visit(ast::JumpStatement& statement) {
    if (loopStack.empty()) {
        semanticError("`" + statement.jumpKeyword.value + "` statement not in loop or switch",
                statement.jumpKeyword.context);
        return;
    }
    const auto& loop = loopStack.back();
    switch (statement.jumpKind()) {
    case ast::JumpKind::Break:
        statement.setJumpTo(annotations(), *loop.exit);
        break;
    case ast::JumpKind::Continue:
        if (!loop.cont) {
            semanticError("`continue` statement not in loop", statement.jumpKeyword.context);
            return;
        }
        statement.setJumpTo(annotations(), *loop.cont);
        break;
    }
}

void SemanticAnalysisVisitor::visit(ast::SwitchStatement& statement) {
    symbolTable.enterBlockScope();
    statement.expression->accept(*this);
    type::Type controlType = type::signedInteger();
    if (statement.expression->hasAnalyzedValue(annotations())) {
        if (type::isIntegral(statement.expression->valueType(annotations()))) {
            controlType = applyIntegerPromotion(*statement.expression, symbolTable, annotations());
        } else {
            semanticError("switch quantity is not an integer", statement.expression->getContext());
        }
    }

    auto exitLabel = symbolTable.newLabel();
    statement.setExitLabel(annotations(), exitLabel);
    statement.setCaseTemp(annotations(), symbolTable.createTemporarySymbol(controlType));

    symbols::LabelEntry* continueLabel = nullptr;
    if (!loopStack.empty()) {
        continueLabel = loopStack.back().cont;
    }
    // break → switch exit; continue only if nested in a loop (cont may be null).
    loopStack.push_back({ nullptr, continueLabel, statement.getExitLabel(annotations()) });
    switchStack.push_back(&statement);

    visitInScope(*statement.body);

    switchStack.pop_back();
    loopStack.pop_back();
    symbolTable.exitBlockScope();
}

void SemanticAnalysisVisitor::visit(ast::CaseLabel& statement) {
    // Always attach a codegen label so the node is well-formed even when illegal.
    statement.setLabel(annotations(), symbolTable.newLabel());

    if (switchStack.empty()) {
        semanticError("case label not within a switch statement", statement.caseExpression->getContext());
        statement.statement->accept(*this);
        return;
    }

    statement.caseExpression->accept(*this);
    type::IntegerConstant value;
    if (!statement.caseExpression->evaluateConstant(value) || !type::isIntegral(value.type)) {
        semanticError("case label is not an integer constant expression", statement.caseExpression->getContext());
        statement.statement->accept(*this);
        return;
    }
    value = type::convert(value, switchStack.back()->getCaseTemp(annotations())->getType());
    statement.setCaseValue(value);
    for (const auto* existing : switchStack.back()->getCases()) {
        if (existing->getCaseValue().bits == value.bits) {
            semanticError("duplicate case value", statement.caseExpression->getContext());
            statement.statement->accept(*this);
            return;
        }
    }
    switchStack.back()->addCase(&statement);

    statement.statement->accept(*this);
}

void SemanticAnalysisVisitor::visit(ast::DefaultLabel& statement) {
    // Always attach a label for codegen, even when the label is illegal / duplicate.
    statement.setLabel(annotations(), symbolTable.newLabel());

    if (switchStack.empty()) {
        semanticError("default label not within a switch statement", statement.defaultKeyword.context);
        statement.statement->accept(*this);
        return;
    }

    if (switchStack.back()->getDefaultLabel()) {
        // Keep the first default for codegen; ignore subsequent ones as targets.
        semanticError("multiple default labels in switch", statement.defaultKeyword.context);
    } else {
        switchStack.back()->setDefaultLabel(&statement);
    }

    statement.statement->accept(*this);
}

void SemanticAnalysisVisitor::visit(ast::GotoStatement& statement) {
    pendingGotos.push_back(&statement);
}

void SemanticAnalysisVisitor::visit(ast::LabeledStatement& statement) {
    // Always attach a codegen label so the statement node is well-formed even when
    // the name is a duplicate (goto targets keep the first definition only).
    auto label = symbolTable.newLabel();
    statement.setLabel(annotations(), label);
    if (namedLabels.find(statement.getLabelName()) != namedLabels.end()) {
        semanticError("duplicate label `" + statement.getLabelName() + "`", statement.name.context);
    } else {
        namedLabels.insert({ statement.getLabelName(), label });
    }
    statement.statement->accept(*this);
}

void SemanticAnalysisVisitor::visit(ast::ReturnStatement& statement) {
    if (!symbolTable.isAtFileScope() && symbolTable.currentFunctionEntry().isNoreturn()) {
        const translation_unit::Context where = statement.returnExpression
                ? statement.returnExpression->getContext()
                : symbolTable.currentFunctionEntry().getContext();
        semanticError("function declared noreturn returns", where);
    }
    if (!statement.returnExpression) {
        return;
    }
    statement.returnExpression->accept(*this);
    auto* retExpr = statement.returnExpression.get();
    if (!retExpr->hasAnalyzedValue(annotations())) {
        return;
    }
    if (symbolTable.isAtFileScope()) {
        rejectFunctionValue(retExpr->expressionType(), retExpr->getContext());
        return;
    }
    const type::Type returnType = symbolTable.currentFunctionEntry().returnType();
    convertAsIfByAssignment(*retExpr, returnType, retExpr->getContext());
}

void SemanticAnalysisVisitor::visit(ast::ExpressionStatement& statement) {
    statement.expression->accept(*this);
}

void SemanticAnalysisVisitor::visit(ast::NullStatement&) {
}

void SemanticAnalysisVisitor::visitInScope(ast::AbstractSyntaxTreeNode& node) {
    symbolTable.enterBlockScope();
    node.accept(*this);
    symbolTable.exitBlockScope();
}

void SemanticAnalysisVisitor::visit(ast::IfStatement& statement) {
    symbolTable.enterBlockScope();
    statement.testExpression->accept(*this);
    requireScalarValue(*statement.testExpression);
    visitInScope(*statement.body);
    if (statement.elseBody) {
        visitInScope(*statement.elseBody);
        statement.setExitLabel(annotations(), symbolTable.newLabel());
    }
    statement.setFalsyLabel(annotations(), symbolTable.newLabel());
    symbolTable.exitBlockScope();
}

void SemanticAnalysisVisitor::visit(ast::LoopStatement& loop) {
    const ast::LoopKind kind = loop.header->loopKind();
    symbolTable.enterBlockScope();
    if (kind == ast::LoopKind::DoWhile) {
        visitInScope(*loop.header);
    } else {
        loop.header->accept(*this);
    }
    switch (kind) {
    case ast::LoopKind::For:
    case ast::LoopKind::While:
        // for-with-increment: continue before increment. while: continue → entry.
        if (loop.header->increment) {
            loop.header->setLoopContinue(annotations(), symbolTable.newLabel());
        } else {
            loop.header->setLoopContinue(annotations(), *loop.header->getLoopEntry(annotations()));
        }
        break;
    case ast::LoopKind::DoWhile:
        // header preassigns continue (before the test).
        break;
    }
    loopStack.push_back({ loop.header->getLoopEntry(annotations()), loop.header->getLoopContinue(annotations()), loop.header->getLoopExit(annotations()) });
    visitInScope(*loop.body);
    loopStack.pop_back();
    symbolTable.exitBlockScope();
}

void SemanticAnalysisVisitor::visit(ast::ForLoopHeader& loopHeader) {
    loopHeader.initialization.accept(*this);
    if (loopHeader.clause) {
        loopHeader.clause->accept(*this);
        requireScalarValue(*loopHeader.clause);
    }
    if (loopHeader.increment) {
        loopHeader.increment->accept(*this);
    }

    loopHeader.setLoopEntry(annotations(), symbolTable.newLabel());
    loopHeader.setLoopExit(annotations(), symbolTable.newLabel());
}

void SemanticAnalysisVisitor::visit(ast::WhileLoopHeader& loopHeader) {
    loopHeader.clause->accept(*this);
    requireScalarValue(*loopHeader.clause);

    loopHeader.setLoopEntry(annotations(), symbolTable.newLabel());
    loopHeader.setLoopExit(annotations(), symbolTable.newLabel());
}

void SemanticAnalysisVisitor::visit(ast::DoWhileLoopHeader& loopHeader) {
    loopHeader.clause->accept(*this);
    requireScalarValue(*loopHeader.clause);

    loopHeader.setLoopEntry(annotations(), symbolTable.newLabel());
    // continue jumps here (re-test), not to the body entry.
    loopHeader.setLoopContinue(annotations(), symbolTable.newLabel());
    loopHeader.setLoopExit(annotations(), symbolTable.newLabel());
}


} // namespace semantic_analyzer
